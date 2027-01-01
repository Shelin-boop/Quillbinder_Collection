#include "ui/RevisionList.h"
#include "ui/LicensesDialog.h"
#include "core/PathSafety.h"
#include "core/collab/Gate.h"
#include "core/collab/HostSession.h"
#include "core/TargetMath.h"
#include "core/TestSwitches.h"
#include "ui/Ask.h"
#include "ui/LinkOpen.h"
#include "ui/MainWindow.h"
#include "ui/BatteryWarning.h"
#include <cstdlib>
#include "ui/UninstallDialog.h"
#include "core/Uninstall.h"
#include "ui/ReadAloudController.h"
#include "ui/LiveSyncControl.h"
#include "ui/MainWindowLiveSync.h"
#include "ui/ProjectCryptoUi.h"
#include "core/crypto/Vault.h"
#include <memory>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QSet>
#include "ui/ManualWindow.h"
#include "ui/BarDock.h"
#include "ui/GripBar.h"
#include "ui/SharedFolder.h"
#include "ui/SideBar.h"
#include "ui/ToolbarConfig.h"
#include "ui/UndoNames.h"
#include "ui/WindowCare.h"
#include "core/SettingsLayer.h"
#include "ui/LookMenu.h"
#include "ui/ProjectLook.h"
#include "import/ScrivenerFormat.h"
#include "import/ScrivenerImporter.h"
#include "ui/MediaPlayback.h"
#include "ui/MediaView.h"
#include "ui/DragDrop.h"
#include "ui/QuickRef.h"
#include "text/RtfIO.h"
#include "ui/Copyholder.h"
#include "ui/PageDialogs.h"
#include <QJsonDocument>
#include <QJsonObject>
#include "text/PageLayout.h"
#include "core/Platform.h"
#include "core/Paths.h"
#include "core/Timing.h"
#include "text/MarkdownIO.h"
#include "AppInfo.h"
#include "core/Backup.h"
#include "core/Portable.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/ItemIcons.h"
#include "core/ProjectPapers.h"
#include "core/ProjectTemplates.h"
#include "core/Search.h"
#include "ui/SearchTools.h"
#include "core/Snapshots.h"
#include "import/FileImporter.h"
#include "text/DirectFormat.h"
#include "text/DisplayFormat.h"
#include "text/ProjectFontFiles.h"
#include "ui/FormatDialogs.h"
#include "ui/FormattingChange.h"
#include "ui/Ruler.h"
#include "text/TextUtil.h"
#include "core/Addons.h"
#include "core/CrashGuard.h"
#include "core/Launcher.h"
#include "ui/AddonDialogs.h"
#include "ui/AppMenuEntry.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/BookmarkList.h"
#include "ui/CompileDialog.h"
#include "ui/FocusLine.h"
#include "ui/Corkboard.h"
#include "ui/CrashDialogs.h"
#include "ui/Commands.h"
#include "ui/ToolHost.h"
#include "ui/DocMirror.h"
#include "ui/Inspector.h"
#include "ui/handwriting/HandwritingController.h"
#include "ui/handwriting/OnnxRecognizer.h"
#include "ui/MindMapController.h"
#include "ui/MindMapDoc.h"
#include "ui/MindMapUi.h"
#include "core/SeriesPlaces.h"
#include "ui/ObjectsUi.h"
#include "ui/SeriesUi.h"
#include "ui/ColorPickButton.h"
#include "ui/ViewMemory.h"
#include "ui/MindMapView.h"
#include "ui/NoteFormatTarget.h"
#include "core/Objects.h"
#include "ui/Layouts.h"
#include "ui/OptionsDialog.h"
#include "ui/FirstStartDialog.h"
#include "ui/ColorPalette.h"
#include "ui/Zoom.h"
#include "ui/PrintDialogs.h"
#include "ui/Printing.h"
#include "ui/ThemeDialogs.h"
#include "ui/Outliner.h"
#include "ui/ProjectSettingsDialog.h"
#include "ui/Profiles.h"
#include "ui/SpellChecker.h"
#include "ui/StartDialog.h"
#include "ui/StoryWindow.h"
#include "ui/StyleDialogs.h"
#include "ui/TargetLineEdit.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"
#include "ui/ToolDialogs.h"
#include "ui/Windows.h"
#include "ui/FontBox.h"

#include <QAction>
#include <cstdio>
#include <QLocalServer>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QAbstractSpinBox>
#include <QKeyEvent>
#include <QVBoxLayout>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDate>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QSysInfo>
#include <QInputDialog>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QTreeWidget>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QProgressDialog>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include "ui/FooterStatus.h"
#include "ui/MessageLine.h"
#include "core/ModelMemory.h"
#include <QPrinter>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextDocumentFragment>
#include <QTextList>
#include <QThread>
#include <QTimer>
#include <QShowEvent>
#include <QWindow>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>

namespace qb {

namespace {
// A double click on the divider between the two editors makes them equally large.
class SplitEqualizer : public QObject
{
public:
    explicit SplitEqualizer(QSplitter *split) : QObject(split), m_split(split)
    {
        if (QSplitterHandle *h = split->handle(1)) {
            h->installEventFilter(this);
            h->setToolTip(QObject::tr("Double-click to make both editors the same size"));
        }
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::MouseButtonDblClick) {
            const QList<int> sizes = m_split->sizes();
            const int total = sizes.value(0) + sizes.value(1);
            if (total > 0)
                m_split->setSizes({total / 2, total - total / 2});
            return true;
        }
        return QObject::eventFilter(o, e);
    }

private:
    QSplitter *m_split;
};
} // namespace

// ------------------------------------------------------------------ construction

namespace {
// Notes the time of every key press and mouse click for Automatic Quit (0.21).
// Qt's own animations of menus, lists, tooltips and tool boxes (sliding or fading in) stay
// off (0.60.5): a desktop theme may ask for them, and they make menus look slow.
void noUiAnimations()
{
    for (Qt::UIEffect e : {Qt::UI_AnimateMenu, Qt::UI_FadeMenu, Qt::UI_AnimateCombo, Qt::UI_AnimateTooltip,
                           Qt::UI_FadeTooltip, Qt::UI_AnimateToolBox})
        QApplication::setEffectEnabled(e, false);
}

class InputWatch : public QObject
{
public:
    explicit InputWatch(MainWindow *w) : QObject(w), m_window(w) {}
    bool eventFilter(QObject *o, QEvent *e) override
    {
        switch (e->type()) {
        case QEvent::KeyPress:
        case QEvent::MouseButtonPress:
        case QEvent::Wheel:
            if (m_window)
                m_window->noteInput(QDateTime::currentDateTime());
            break;
        case QEvent::ThemeChange: // the desktop theme changed: Qt has read its effects again
            noUiAnimations();
            break;
        case QEvent::Show:
            aboveToolWindow(o);
            break;
        default: break;
        }
        return QObject::eventFilter(o, e);
    }

private:
    // a dialog opened from a tool window (the Styles panel) belongs to that window, so the window manager keeps it
    // above the panel (0.40.3). Qt 6.12 gives such a dialog the main window as its transient parent (Qt 6.4 took the
    // tool window); set here, before the dialog's window is shown (0.80.0)
    static void aboveToolWindow(QObject *o)
    {
        auto *w = qobject_cast<QWidget *>(o);
        if (!w || !w->isWindow() || !w->parentWidget()
            || (w->windowType() != Qt::Dialog && w->windowType() != Qt::Sheet))
            return;
        QWidget *owner = w->parentWidget()->window();
        if (!owner || owner->windowType() != Qt::Tool || !owner->windowHandle())
            return;
        if (!w->windowHandle())
            w->winId();
        if (QWindow *h = w->windowHandle(); h && h->transientParent() != owner->windowHandle())
            h->setTransientParent(owner->windowHandle());
    }

    QPointer<MainWindow> m_window;
};
} // namespace

// 0.109.0 (the audit of 2026-12-18, item 374): Import > Files, a drop of files and the like read each text file in a worker
// thread; while one takes longer than a moment, a progress window names it and offers Cancel (the window stays responsive)
static bool readInWorker(const QString &fileName, int index, int count, const std::function<void()> &read)
{
    QThread *t = QThread::create(read);
    QEventLoop loop;
    QObject::connect(t, &QThread::finished, &loop, &QEventLoop::quit);
    t->start();
    if (!t->wait(150)) {
        QWidget *owner = QApplication::activeWindow();
        QProgressDialog dlg(count > 1 ? MainWindow::tr("Importing %1 (%2 of %3)...").arg(fileName).arg(index + 1).arg(count)
                                      : MainWindow::tr("Importing %1...").arg(fileName),
                            MainWindow::tr("Cancel"), 0, 0, owner);
        dlg.setObjectName(QStringLiteral("importProgress"));
        dlg.setWindowTitle(MainWindow::tr("Import"));
        dlg.setWindowModality(Qt::WindowModal);
        dlg.setMinimumDuration(0);
        dlg.setAutoClose(false);
        dlg.setAutoReset(false);
        QObject::connect(&dlg, &QProgressDialog::canceled, &loop, &QEventLoop::quit);
        QObject::connect(&dlg, &QDialog::rejected, &loop, &QEventLoop::quit); // (Esc closes it too: the same as Cancel)
        dlg.show();
        if (!t->isFinished())
            loop.exec();
        if (!t->isFinished()) {
            // cancelled: the read is left to end by itself; its result is thrown away
            QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
            return false;
        }
    }
    t->wait();
    delete t;
    return true;
}

MainWindow::MainWindow()
{
    setWindowTitle(QStringLiteral(QB_APP_NAME));
    setWindowIcon(QIcon(QStringLiteral(":/app/quillbinder.svg")));
    setAcceptDrops(false);
    importer::setReadRunner(readInWorker);

    m_mainSplit = new QSplitter(Qt::Horizontal, this);
    m_binder = new BinderPanel(m_mainSplit);
    // the editors with the bar for offers of the format bar above them
    auto *editorArea = new QWidget(m_mainSplit);
    m_editorArea = editorArea;
    editorArea->setObjectName(QStringLiteral("editorArea"));
    auto *editorLayout = new QVBoxLayout(editorArea);
    editorLayout->setContentsMargins(0, 0, 0, 0);
    editorLayout->setSpacing(0);
    m_fontScope = new FontScopeBar(editorArea);
    connect(m_fontScope, &FontScopeBar::accepted, this, &MainWindow::acceptFontOffer);
    m_editorSplit = new QSplitter(Qt::Vertical, editorArea);
    editorLayout->addWidget(m_fontScope);
    editorLayout->addWidget(m_editorSplit, 1);
    m_panes[0] = new EditorPane(m_editorSplit);
    m_panes[1] = new EditorPane(m_editorSplit);
    m_panes[1]->hide();
    m_inspector = new Inspector(m_mainSplit);
    m_inspector->installEventFilter(this); // (0.103.1, item 227: placeStanding)
    // 0.106.0 (item 254): each pane in a frame with its two side bars (toolbars at the pane's sides), and the window's middle
    // part with the side bars of its left and right edges
    m_paneFrames[0] = new PaneFrame(m_binder, 0, m_mainSplit);
    m_paneFrames[1] = new PaneFrame(editorArea, 1, m_mainSplit);
    m_paneFrames[2] = new PaneFrame(m_inspector, 2, m_mainSplit);
    m_mainSplit->addWidget(m_paneFrames[0]);
    m_mainSplit->addWidget(m_paneFrames[1]);
    m_mainSplit->addWidget(m_paneFrames[2]);
    m_mainSplit->setStretchFactor(0, 0);
    m_mainSplit->setStretchFactor(1, 1);
    m_mainSplit->setStretchFactor(2, 0);
    m_mainSplit->setSizes({260, 800, 300});
    m_mainSplit->setChildrenCollapsible(false);
    initPaneSplitters(); // 0.93.0: the row of the binder and the inspector for an upright window
    m_middle = new QWidget(this);
    m_middle->setObjectName(QStringLiteral("windowMiddle"));
    {
        auto *mid = new QHBoxLayout(m_middle);
        mid->setContentsMargins(0, 0, 0, 0);
        mid->setSpacing(0);
        m_edgeBars[0] = new SideBar(barplaces::Left, m_middle);
        m_edgeBars[1] = new SideBar(barplaces::Right, m_middle);
        mid->addWidget(m_edgeBars[0]);
        mid->addWidget(m_mainSplit, 1);
        mid->addWidget(m_edgeBars[1]);
    }
    setCentralWidget(m_middle);
    // 0.99.0 (item 112): handwriting: the button, the modes and the one writing area; a mode needs a recognizer, so the first use
    // (and every use while none is installed) opens File > Options > Handwriting
    handwriting::installOnnxRecognizer(this); // 0.99.0 (part 2): the recognizer and the Install button of the page
    m_handwriting = new handwriting::HandwritingController(this, m_inspector);
    connect(m_handwriting, &handwriting::HandwritingController::settingsRequested, this,
            [this] { OptionsDialog::run(this, [](OptionsDialog &d) { d.showSection(OptionsDialog::SGeneral, tr("Handwriting")); }); });
    QTimer::singleShot(0, this, [this] { m_handwriting->applyStored(); });
    m_active = m_panes[0];
    connectPane(m_panes[0]);
    connectPane(m_panes[1]);
    dnd::installFileProvider(); // documents dragged to the file manager become files
    QTimer::singleShot(0, this, [this] { liveSyncInstallUi(); }); // 0.99.0 (Live Sync): after the bars exist
    new SplitEqualizer(m_editorSplit); // a double click on the divider gives both editors the same room

    m_panes[1]->setStateSuffix(QStringLiteral("1"));
    commands::clear();
    toolhost::host().setWindow(this);
    // 0.99.0: "Model change in progress" in the message line while an AI model unloads or loads (core/ModelMemory.h)
    {
        auto &mm = modelmem::ModelMemory::instance();
        auto show = [this](bool on) {
            // both lines are cleared; the text goes where the writer looks: under the inspector, else under the binder
            if (m_binder && m_binder->messageLine()) // (0.103.1: messageLine() is the inspector's while it shows)
                m_binder->messageLine()->setStatus(QString());
            if (m_inspector && m_inspector->messageLine())
                m_inspector->messageLine()->setStatus(QString());
            if (on && modelLine())
                modelLine()->setStatus(tr("Model change in progress"));
        };
        connect(&mm, &modelmem::ModelMemory::changeActiveChanged, this, show);
        show(mm.changeActive());
        mm.startWatching();   // the idle timer and the system's low-memory signal (once)
    }
    // 0.104.0 (item 233): the warning when an AI function works on battery (ui/BatteryWarning.h; the source: core/Power.h)
    m_batteryWarning = new BatteryWarning(this);
    createActions();
    createExtraActions();
    createToolActions();
    createRevisionTab(); // 0.116.0
    createPaneActions(); // 0.93.0: View > Layout
    createSmallActions(); // 0.99.0 (item 122): View > Small Interface
    createMenus();
    commands::addFromMenuBar(menuBar());
    for (QAction *ac : actions()) // commands that sit in no menu
        if (!ac->objectName().isEmpty() && !commands::find(ac->objectName())) {
            // (0.114.0) a writing tool's command in File > Options > General > AI Models is listed with Options, not under "Other"
            const commands::Command *options = ac->property("qbToolPlace").toString() == QLatin1String("ai-models") ? commands::find(QStringLiteral("options")) : nullptr;
            if (options)
                commands::add(ac, options->category, options->label());
            else
                commands::add(ac, tr("Other"));
        }
    createToolBars();
    createFormatBar();
    createIconBar();
    createProfileBars(); // 0.95.0
    createReadAloudBar(); // 0.99.0 (item 114)
    createSmallInterface(); // 0.99.0 (item 122): the round buttons and the slide-in panels
    // the fields on the toolbars (quick search, style, font, size ...) in the color of the
    // menus and toolbars, not of lists (0.60.3)
    for (QToolBar *bar : m_bars)
        theme::panelFields(bar);
    theme::panelFields(m_iconBar);
    theme::panelFields(m_profileBar);
    theme::panelFields(m_labelBar);
    theme::panelFields(m_statusesBar);
    rebuildStyleActions();
    rebuildScriptActions();
    rebuildLayoutActions();
    commands::apply();
    rebuildToolBars();
    connect(&layouts::Notifier::instance(), &layouts::Notifier::changed, this, [this] {
        rebuildLayoutActions();
        commands::apply();
    });

    // binder
    connect(m_binder, &BinderPanel::selectionChanged, this, [this](const QList<BinderItem *> &items) {
        if (!m_project || m_updatingUi)
            return;
        if (m_liveSyncUi) // 0.99.0 (Live Sync): the tab and the bars follow the chosen document
            liveSyncSelected(items.size() == 1 ? items.first()->id : QString());
        EditorPane *target = binderTarget();
        if (m_quickSearchMark && !m_binder->showsSearchResults()) {
            // the matches of a quick search are marked until another document is chosen
            m_quickSearchMark = false;
            applySearchHighlights();
        }
        if (target && items != target->items() && !items.isEmpty()) {
            loadInPane(target, items);
            // a search result: its first match is selected and shown (0.14.1)
            if (m_binder->showsSearchResults())
                QTimer::singleShot(0, target, [target] { target->revealFirstMatch(); });
        }
        if (!items.isEmpty() && (!target || target == nullptr)) {
            m_inspector->setItem(items.size() == 1 ? items.first() : nullptr);
        } else if (target && items.size() == 1 && m_inspector->item() != items.first()) {
            // the pane may show the chosen document already while the inspector shows another one (it follows the
            // active pane): after a choice in the binder the inspector shows the chosen document (0.94.0, item 32)
            m_inspector->setItem(items.first());
        }
        // 0.94.0 (item 67): a document that stands for an Object shows the Object
        if (items.size() == 1) {
            const QString oid = sheetObjectOf(items.first());
            if (!oid.isEmpty())
                showObject(oid);
        }
        updateActions();
        updateMindMapActions();
    });
    connect(m_binder, &BinderPanel::searchChanged, this, &MainWindow::applySearchHighlights);
    connect(m_binder, &BinderPanel::contextMenuRequested, this,
            [this](const QPoint &pos) { showItemContextMenu(pos, int(lookmenu::Part::Binder)); });
    connect(m_binder, &BinderPanel::backgroundMenuRequested, this, &MainWindow::showBinderBackgroundMenu);
    connect(m_binder, &BinderPanel::newDocumentRequested, this, [this] { a[QStringLiteral("newText")]->trigger(); });
    connect(m_binder, &BinderPanel::searchHitRequested, this, &MainWindow::stepSearchHit); // 0.108.0 (item 363)
    connect(m_binder, &BinderPanel::openRequested, this, [this] {
        if (!m_project)
            return;
        EditorPane *target = binderTarget();
        if (!target)
            target = m_active;
        const QList<BinderItem *> items = m_binder->selectedItems();
        if (!target || items.isEmpty())
            return;
        // 0.94.0 (item 67): a document that stands for an Object opens the Object
        if (items.size() == 1) {
            const QString oid = sheetObjectOf(items.first());
            if (!oid.isEmpty()) {
                if (ObjectsWindow *ow = ObjectsWindow::open(m_project.get(), oid, this))
                    ow->activateWindow();
                return;
            }
        }
        if (items != target->items())
            loadInPane(target, items);
        target->focusEditor();
    });
    connect(m_binder, &BinderPanel::newFolderRequested, this, [this] { a[QStringLiteral("newFolder")]->trigger(); });
    connect(m_binder, &BinderPanel::trashRequested, this, [this] { a[QStringLiteral("trash")]->trigger(); });
    connect(m_binder, &BinderPanel::quickReferenceRequested, this, [this] {
        for (BinderItem *it : m_binder->selectedItems())
            openQuickReference(it);
    });

    // inspector
    connect(m_inspector, &Inspector::openItemRequested, this, [this](BinderItem *it) { loadInPane(m_active, {it}); });
    // a comment of a folder's document (0.17): shown in the editor where it is
    connect(m_inspector, &Inspector::openNoteRequested, this, [this](BinderItem *it, const QString &noteId) {
        if (!m_project || !it)
            return;
        auto select = [this, it, noteId]() -> bool {
            for (TextEditor *e : m_active->textView()->editors())
                if (e->item() == it && e->selectNote(noteId)) {
                    e->setFocus();
                    return true;
                }
            return false;
        };
        if (select())
            return;
        loadInPane(m_active, {it});
        QTimer::singleShot(0, this, [select] { select(); });
    });
    connect(m_inspector, &Inspector::openMindMapWindow, this, [this](MindMapDoc *doc) { MindMapWindow::open(doc, this); });
    // 0.92.0: the fixed mind map (the pin of a binder row, the bar at the binder's bottom, the pin button of the tab)
    connect(m_inspector, &Inspector::mindMapFixToggleRequested, this, [this] {
        if (m_fixedMindMapId.isEmpty())
            fixMindMap(m_inspector->item());
        else
            releaseMindMap();
    });
    connect(m_binder, &BinderPanel::fixMindMapRequested, this, &MainWindow::fixMindMap);
    connect(m_binder, &BinderPanel::releaseMindMapRequested, this, &MainWindow::releaseMindMap);
    connect(m_inspector, &Inspector::openObjectsWindow, this, [this](const QString &id) {
        if (m_project)
            if (ObjectsWindow *ow = ObjectsWindow::open(m_project.get(), id, this))
                shareShortcuts(ow); // Ctrl+B and the like in the text of objects (0.21.1)
    });
    connect(m_inspector, &Inspector::objectLinkActivated, this, [this](const QString &href) { openLink(nullptr, href); });
    // document links in mind map notes open as document links in the text do (Options > Behaviors)
    MindMapController::setDocumentOpener([this](const QString &href) {
        if (!m_project)
            return;
        openLink(m_active, href);
        raise();
        activateWindow();
    });
    connect(m_inspector, &Inspector::keywordsDialogRequested, this, [this] { a[QStringLiteral("keywords")]->trigger(); });
    connect(m_inspector, &Inspector::projectSettingsRequested, this, [this](int page) {
        if (!m_project)
            return;
        ProjectSettingsDialog dlg(m_project.get(), page, this);
        dlg.exec();
    });

    // context menu entries in every text editor
    setTextEditorContextHook([this](TextEditor *ed, QMenu *menu, const QPoint &) {
        timing::Laps laps;
        menu->addSeparator();
        QMenu *styles = menu->addMenu(tr("Style"));
        styles->setObjectName(QStringLiteral("contextStyleMenu"));
        fillStyleList(styles, ed);
        laps.lap("styles");
        menu->addAction(a[QStringLiteral("comment")]);
        menu->addAction(a[QStringLiteral("footnote")]);
        menu->addAction(a[QStringLiteral("annotation")]);
        menu->addAction(a[QStringLiteral("inlineFootnote")]);
        if (!ed->noteIdAt(ed->textCursor().position()).isEmpty())
            menu->addAction(tr("Remove Note"), this, [ed] { ed->removeNoteAtCursor(); });
        menu->addAction(a[QStringLiteral("docLink")]);
        if (!ed->anchorAtCursor().isEmpty()) {
            const QString href = ed->anchorAtCursor();
            menu->addAction(tr("Open Link"), this, [this, href] { openLink(m_active, href); });
            menu->addAction(tr("Remove Link"), this, [ed] {
                QTextCursor c = ed->textCursor();
                if (!c.hasSelection())
                    c.select(QTextCursor::WordUnderCursor);
                QTextCharFormat f;
                f.setAnchor(false);
                f.setAnchorHref(QString());
                f.setFontUnderline(false);
                f.clearForeground();
                c.mergeCharFormat(f);
            });
        }
        if (!ed->isNotes()) {
            menu->addSeparator();
            menu->addAction(a[QStringLiteral("split")]);
            menu->addAction(a[QStringLiteral("splitTitle")]);
        }
        // the look of what was clicked: the notes are part of the inspector, composition mode has
        // its own colors, every other text is the editor's (0.40.2)
        const lookmenu::Part part = ed->isNotes()                                ? lookmenu::Part::Inspector
                                    : qobject_cast<CompositionWindow *>(ed->window()) ? lookmenu::Part::Composition
                                                                                        : lookmenu::Part::Editor;
        laps.lap("notes+links");
        // 0.99.0: on a misspelled word the Appearance menu sits in the short menu right after Ignore, not three
        // levels down in "More Commands"
        QMenu *top = menu->objectName() == QLatin1String("spellingMore") ? qobject_cast<QMenu *>(menu->parentWidget()) : nullptr;
        if (top && top->actions().contains(menu->menuAction()) && top->actions().indexOf(menu->menuAction()) > 0)
            lookmenu::add(top, part, this, top->actions().at(top->actions().indexOf(menu->menuAction()) - 1));
        else
            lookmenu::add(menu, part, this);
        laps.lap("appearance");
        laps.print("right-click menu, program entries");
    });
    // "Appearance Options..." of those menus: File > Options > Appearance at the part's page,
    // showing the open project's look
    lookmenu::setOptionsOpener([this](const QString &page) {
        OptionsDialog::run(this, [page](OptionsDialog &dlg) { dlg.showSection(OptionsDialog::SAppearance, page); });
    });
    // 0.62: a project's own settings over the program's; what reads the settings reads them again
    settingslayer::setReloader([this] {
        AppSettings::instance().load();
        MindMapPrefs::instance().load();
        commands::reload();
        look::setProgramSettingsAlways(!settingslayer::projectFirst());
        emit AppSettings::instance().changed();
        rebuildToolBars();
    });
    look::setProgramSettingsAlways(!settingslayer::projectFirst());

    connect(&AppSettings::instance(), &AppSettings::changed, this, &MainWindow::applySettings);
    // File > Options > General > Reset All Warnings: the project's "don't ask again" answers, too (0.21)
    connect(&AppSettings::instance(), &AppSettings::warningsReset, this, [this] {
        if (!m_project)
            return;
        for (const QString &k : m_project->uiState.keys())
            if (k.endsWith(QLatin1String("DontAsk")))
                m_project->uiState.remove(k);
    });
    // a new default text zoom (File > Options > Editing) reaches the open project's editors (0.21)
    connect(&zoom::notifier(), &zoom::Notifier::changed, this, [this](const QString &key, double f) {
        if (m_project && key == QLatin1String(zoom::kEditor))
            m_project->docs()->setZoom(f);
    });
    // File > Options > General > Automatic Quit (0.21): every key and mouse input counts
    m_lastInput = QDateTime::currentDateTime();
    qApp->installEventFilter(new InputWatch(this));
    windowcare::install(); // 0.90.1: dialogs fit the screen, the keyboard comes back, readable placeholders
    setupUndoNames();      // 0.90.1: Undo and Redo name their step (UR-12)
    noUiAnimations();
    m_autoQuitTimer = new QTimer(this);
    m_autoQuitTimer->setInterval(20000);
    connect(m_autoQuitTimer, &QTimer::timeout, this, [this] {
        if (!autoQuitDue())
            return;
        crash::note(QStringLiteral("automatic quit after %1 min without input").arg(AppSettings::instance().autoQuitMinutes));
        close();
    });
    m_autoQuitTimer->start();
    // "Use Current" buttons in the options and the project settings
    // (0.64.1: guarded, a window deleted before the options were opened again left it dangling; tests)
    currentFormatting::setProvider([self = QPointer<MainWindow>(this)](Formatting *f) {
        return self && self->formattingAtCursor(self->m_active ? self->m_active->currentEditor() : nullptr, f);
    });
    m_focusLinks << connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        if (!now || m_ending)
            return;
        // the text field the format bar acts on (0.21.1): the one the keyboard was in last,
        // also while the keyboard is on the format bar (the size field) or in a popup
        if (qobject_cast<TextEditor *>(now) || qobject_cast<ObjectTextEdit *>(now)) {
            m_lastTextField = qobject_cast<QTextEdit *>(now);
            // 0.115.0: the format bar follows the cursor in the text of an object, too
            if (auto *o = qobject_cast<ObjectTextEdit *>(now)) {
                connect(o, &QTextEdit::cursorPositionChanged, this, &MainWindow::updateFormatBar, Qt::UniqueConnection);
                connect(o, &QTextEdit::selectionChanged, this, &MainWindow::updateFormatBar, Qt::UniqueConnection);
            }
        } else {
            bool bar = false;
            for (QToolBar *one : m_bars)
                bar = bar || (one && one->isAncestorOf(now));
            const bool popup = now->window() && (now->window()->windowType() == Qt::Popup || qobject_cast<QMenu *>(now->window()));
            if (!bar && !popup)
                m_lastTextField = nullptr;
        }
        for (EditorPane *p : m_panes)
            if (p->isAncestorOf(now) && p != m_active)
                setActivePane(p);
        updateFormatBar();
        // the inspector shows the copyholder's document while the keyboard is in it
        if (m_active && m_active->hasCopyholder() && m_active->isAncestorOf(now))
            refreshInspector();
    });

    // 0.99.0 (UR-04): the line around the part that has the keyboard
    m_focusLine = new FocusLine(this, m_binder, m_inspector, [this] { return QList<EditorPane *>{m_panes[0], m_panes[1]}; });

    QSettings s;
    // 0.111.0: the state first. For a window that is already to be maximized and is too small for the state, Qt puts the state by and applies it
    // when the window gets its size. By then the toolbars have been put in anew (below), and the state named places that were gone: a crash.
    restoreState(s.value(QStringLiteral("window/state")).toByteArray());
    restoreGeometry(s.value(QStringLiteral("window/geometry")).toByteArray());
    // 0.106.0 (item 258): closed in full screen: full screen again at the start (File > Options > General)
    m_maximizedBeforeFullScreen = s.value(QStringLiteral("window/maximizedBeforeFullScreen"), isMaximized()).toBool();
    if (AppSettings::instance().reopenFullScreen && s.value(QStringLiteral("window/fullScreen"), false).toBool()) {
        setWindowState(windowState() | Qt::WindowFullScreen);
        m_fullScreenAtShow = true;
    }
    // 0.91.0: a state saved by an earlier version knows two toolbars and the icon bar: the seven bars take their
    // standard places once (later their places come from the state)
    if (!s.value(QStringLiteral("window/barPlaces0910")).toBool()) {
        placeToolBars();
        s.setValue(QStringLiteral("window/barPlaces0910"), true);
    }
    // 0.91.1: the toolbars' rows, order and free space (window/barRows; after 0.91.0: what the state above brought and
    // window/barGaps). Every toolbar is put into the window anew, so nothing of Qt's own toolbar sizes is left over.
    {
        QList<GripBar *> gripBars;
        QStringList rowOne, rowTwo;
        for (toolbars::Bar b : toolbars::allBars()) {
            if (auto *bar = qobject_cast<GripBar *>(m_bars[int(b)])) {
                gripBars << bar;
                (toolbars::isFormatBar(b) ? rowTwo : rowOne) << bar->objectName();
            }
            if (b == toolbars::Bar::Themes)
                if (auto *bar = qobject_cast<GripBar *>(m_profileBar)) { // 0.95.0: the Profiles toolbar stands after Themes
                    gripBars << bar;
                    rowOne << bar->objectName();
                }
        }
        if (auto *bar = qobject_cast<GripBar *>(m_iconBar)) {
            gripBars << bar;
            rowTwo << bar->objectName();
        }
        if (auto *bar = qobject_cast<GripBar *>(m_labelBar)) { // 0.95.0: the Labels toolbar after the icon bar
            gripBars << bar;
            rowTwo << bar->objectName();
        }
        if (auto *bar = qobject_cast<GripBar *>(m_statusesBar)) { // 0.103.1 (item 227): the Status toolbar after Labels
            gripBars << bar;
            rowTwo << bar->objectName();
        }
        if (auto *bar = qobject_cast<GripBar *>(m_readAloudBar)) { // 0.99.0 (item 114): Read Aloud at the end of the first row
            gripBars << bar;
            rowOne << bar->objectName();
        }
        m_barDock = new BarDock(this, gripBars, {rowOne, rowTwo});
        {
            // 0.106.0 (item 254): the side bars by edge: the window's left and right, the panes' sides
            QList<SideBar *> sides(barplaces::kEdges, nullptr);
            sides[barplaces::Left] = m_edgeBars[0];
            sides[barplaces::Right] = m_edgeBars[1];
            for (int p = 0; p < 3; ++p) {
                sides[barplaces::paneEdge(p, false)] = m_paneFrames[p]->leftBar();
                sides[barplaces::paneEdge(p, true)] = m_paneFrames[p]->rightBar();
            }
            m_barDock->setSideBars(sides);
        }
        // 0.106.1 (item 260): the focus line shows only while a toolbar is dragged to a pane's side, around that pane
        // rc8 (item 266): a toolbar the writer puts beside the binder or the inspector adds its width to that pane (the editor gives
        // it), and one taken away gives it back: the pane's list keeps its width (before, the list became narrower by the toolbar's
        // width, and a narrow binder showed a horizontal scroll bar). Loading the places and a profile's places change nothing.
        // (placesChanged comes first, then movedByWriter: the look after the change goes by the flag set meanwhile)
        connect(m_barDock, &BarDock::placesChanged, this, [this] { QTimer::singleShot(0, this, [this] { keepPaneBars(m_barsMovedByWriter); }); });
        auto writerMoved = [this] {
            m_barsMovedByWriter = true;
            QTimer::singleShot(0, this, [this] { keepPaneBars(m_barsMovedByWriter); });
        };
        connect(m_barDock, &BarDock::movedByWriter, this, writerMoved);
        // (View > Toolbars: a toolbar switched on or off by the writer)
        for (auto it = a.cbegin(); it != a.cend(); ++it)
            if (it.key().startsWith(QLatin1String("showBar")) || it.key() == QLatin1String("showFormatBar") || it.key() == QLatin1String("showIconBar")
                || it.key() == QLatin1String("showToolbar"))
                connect(it.value(), &QAction::triggered, this, writerMoved);
        // (a pane shown or hidden: its toolbars come or go with it; only their widths are noted)
        for (const char *k : {"showBinder", "showInspector"})
            if (QAction *ac = a.value(QLatin1String(k)))
                connect(ac, &QAction::toggled, this, [this] { QTimer::singleShot(0, this, [this] { keepPaneBars(false); }); });
        connect(m_barDock, &BarDock::placeChanged, this, [this](int edge) {
            if (m_focusLine)
                m_focusLine->showPlace(barplaces::isPaneEdge(edge) ? m_paneFrames[barplaces::paneOf(edge)] : nullptr);
        });
        m_barDock->load();
    }
    if (!s.contains(QStringLiteral("window/geometry"))) {
        resize(1300, 820);
        // 0.94.0 (item 89): the first time, on a screen narrower than 1600 px, the window opens maximized
        bool maximize = false;
        if (QScreen *sc = QGuiApplication::primaryScreen(); sc && sc->availableGeometry().width() < 1600)
            maximize = true;
        // Windows 0.94.0: not on Qt's offscreen platform (the program checks of the Windows build; its screen is 800 px
        // wide), where showing the maximized window ended the program inside Qt's toolbar layout
        if (QGuiApplication::platformName() == QLatin1String("offscreen"))
            maximize = false;
        if (maximize)
            setWindowState(windowState() | Qt::WindowMaximized);
    }
    m_windowPlaceTimer = new QTimer(this);
    m_windowPlaceTimer->setSingleShot(true);
    m_windowPlaceTimer->setInterval(800);
    connect(m_windowPlaceTimer, &QTimer::timeout, this, &MainWindow::saveWindowPlace);
    loadPaneSettings(s); // 0.93.0: the places and sizes of both shapes; arranged for the window's shape
    a[QStringLiteral("showInspector")]->setChecked(s.value(QStringLiteral("window/inspector"), true).toBool());
    a[QStringLiteral("showBinder")]->setChecked(s.value(QStringLiteral("window/binder"), true).toBool());
    a[QStringLiteral("showToolbar")]->setChecked(s.value(QStringLiteral("window/toolbar"), true).toBool());
    a[QStringLiteral("showFormatBar")]->setChecked(s.value(QStringLiteral("window/formatBar"), true).toBool());
    // restoreState() above may have shown or hidden the bars on its own
    applyBarVisibility();
    // 0.91.0: the icon bar's switch says what the window's state brought (it was off at every start, whatever showed)
    if (m_iconBar) {
        const bool shown = !m_iconBar->isHidden();
        a[QStringLiteral("showIconBar")]->setChecked(shown);
        m_iconBar->setVisible(shown);
    }
    // 0.99.0 (item 122): the small interface: Linux and Windows only what the writer switched on (a profile keeps it); Android
    // the choice (Full, Small, Automatic: below 1920 x 1080 physical pixels)
    {
        if (s.value(QLatin1String(smallui::kKeyOn), false).toBool())
            setSmallInterface(true);
        placeSmallBar(); // (a window state of a run in the small interface may have put the bar in the layout)
    }
    // 0.70.0 (audit A S-01, B S-1): a sign of the save state that is always there. Since 0.93.0 it sits in the empty
    // stretch of the first editor's footer bar (FooterStatus), together with the warning link and the short messages;
    // the window has no status bar row. W4b: the portable program makes no automatic backup until a folder is chosen;
    // the link says so
    connect(m_panes[0]->footerStatus()->backupLabel(), &QLabel::linkActivated, this, [this] {
        OptionsDialog::run(this, [](OptionsDialog &dlg) { dlg.showSection(OptionsDialog::SBackup); });
    });
    connect(&AppSettings::instance(), &AppSettings::changed, this, &MainWindow::updateBackupState);
    connect(&theme::Notifier::instance(), &theme::Notifier::changed, this, &MainWindow::updateBackupState); // its color
    updateBackupState();
    m_saveStateTimer = new QTimer(this);
    m_saveStateTimer->setInterval(1000);
    connect(m_saveStateTimer, &QTimer::timeout, this, &MainWindow::updateSaveState);
    m_saveStateTimer->start();
    m_saveRetry = new QTimer(this);
    m_saveRetry->setSingleShot(true);
    connect(m_saveRetry, &QTimer::timeout, this, &MainWindow::retrySave);
    // 0.70.0 (audit A U-06): a backup shows its progress (after a moment) and can be cancelled; the window is drawn
    // and the freeze watchdog fed meanwhile
    // (one handler for the program: the last window made sets it; it holds the window weakly, since a window can go
    // before the next backup)
    // item 193 (0.102.0): an unencrypted work file of an encrypted backup that could not be removed is named
    backup::setPlainLeftHandler([self = QPointer<MainWindow>(this)](const QStringList &files) {
        if (!self || QB_TEST_ENV_SET("QB_NO_DIALOGS"))
            return;
        auto *box = new QMessageBox(QMessageBox::Warning, MainWindow::tr("Back Up"),
                                    MainWindow::tr("%n unencrypted work file(s) of an encrypted backup could not be removed. They hold the "
                                                   "project's content readable for anyone who can use this computer. Please delete them by hand:\n\n%1",
                                                   nullptr, int(files.size()))
                                        .arg(files.join(QLatin1Char('\n'))),
                                    QMessageBox::Ok, self.data());
        box->setObjectName(QStringLiteral("backupPlainLeft"));
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setModal(false);
        box->show();
    });
    // 0.111.0: the backup that the host of a shared project makes by itself found its drive nearly full
    backup::setFullDriveHandler([self = QPointer<MainWindow>(this)](const QString &text) {
        if (self)
            self->tellBackupDriveFull(text);
    });
    backup::setProgressHandler([self = QPointer<MainWindow>(this)](const QString &what, qint64 done, qint64 total, bool *stop) {
        static QPointer<QProgressDialog> dlg;
        static QElapsedTimer since;
        if (what.isEmpty()) {
            // (hidden at once: a deleteLater() of a longer job runs only when that job is done, and the window stood before everything until then)
            if (dlg) {
                dlg->hide();
                dlg->deleteLater();
            }
            dlg = nullptr;
            since.invalidate();
            return;
        }
        if (!since.isValid())
            since.start();
        if (!dlg && since.elapsed() > 700 && !QB_TEST_ENV_SET("QB_NO_DIALOGS")) {
            dlg = new QProgressDialog(what, MainWindow::tr("Cancel"), 0, 1000, self.data());
            dlg->setObjectName(QStringLiteral("backupProgress"));
            dlg->setWindowTitle(MainWindow::tr("Back Up"));
            dlg->setWindowModality(Qt::ApplicationModal);
            dlg->setMinimumDuration(0);
            dlg->setAutoClose(false);
            dlg->setAutoReset(false);
            if (total <= 0) { // (decrypting: nobody knows how far it is, and it cannot be stopped)
                dlg->setRange(0, 0);
                dlg->setCancelButton(nullptr);
            }
            dlg->show();
        }
        if (dlg) {
            if (total > 0)
                dlg->setValue(int(qMin<qint64>(999, done * 1000 / total)));
            // (setValue() runs the events of the modal window only when the value is a new one: while a backup was decrypted the window stayed empty and
            // the program stood still)
            QCoreApplication::processEvents();
            if (dlg && dlg->wasCanceled() && stop)
                *stop = true;
        } else {
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        }
    });
    applySettings();
    updateActions();
    updateSaveState();
}

QString MainWindow::saveStateText() const { return m_panes[0] ? m_panes[0]->footerStatus()->saveText() : QString(); }

// 0.93.0: a short message of the program, in the footer bar of the first editor for its seconds (0 = until it is
// cleared); the save text comes back after it. 0.103.1 (item 227): while the inspector shows, every short message of the program
// stands at the right of the bottom line, in the inspector's foot (statusLine); a note without a time stays there until it is
// cleared (a standing text, placeStanding).
MessageLine *MainWindow::statusLine() const
{
    if (m_inspector && m_inspector->messageLine() && m_inspector->isVisibleTo(const_cast<MainWindow *>(this)))
        return m_inspector->messageLine();
    return nullptr;
}

void MainWindow::setStanding(const QString &key, const QString &text)
{
    for (int i = int(m_standing.size()) - 1; i >= 0; --i)
        if (m_standing.at(i).first == key)
            m_standing.removeAt(i);
    if (!text.isEmpty())
        m_standing.append({key, text});
    placeStanding();
}

// the standing texts where they show now: the inspector's foot, else the editor's foot (the one set last); the other place is cleared
void MainWindow::placeStanding()
{
    MessageLine *line = statusLine();
    QStringList keys;
    for (const auto &s : std::as_const(m_standing))
        keys << s.first;
    for (MessageLine *l : {m_inspector ? m_inspector->messageLine() : nullptr}) {
        if (!l)
            continue;
        for (const QString &k : {QStringLiteral("note"), QStringLiteral("readAloud")})
            if (!keys.contains(k) || l != line)
                l->setStanding(k, QString());
        if (l == line)
            for (const auto &s : std::as_const(m_standing))
                l->setStanding(s.first, s.second);
    }
    if (!m_panes[0])
        return;
    FooterStatus *fs = m_panes[0]->footerStatus();
    if (!line && !m_standing.isEmpty())
        fs->showNote(m_standing.last().second, 0);
    else if (m_footerStanding)
        fs->clearNote();
    m_footerStanding = !line && !m_standing.isEmpty();
}

void MainWindow::showStatusNote(const QString &text, int ms)
{
    if (ms <= 0) {
        setStanding(QStringLiteral("note"), text);
        return;
    }
    if (MessageLine *l = statusLine()) {
        // the window's newest note shows at once and takes the place of its earlier ones (as in the editor's footer before 0.103.1)
        for (const QString &t : std::as_const(m_timedNotes))
            l->withdraw(t);
        m_timedNotes = {text}; // (clearStatusNote takes it back, as the footer's note was cleared)
        l->postNow(text, ms);
    } else if (m_panes[0])
        m_panes[0]->footerStatus()->showNote(text, ms);
}

void MainWindow::clearStatusNote()
{
    setStanding(QStringLiteral("note"), QString());
    if (m_inspector && m_inspector->messageLine())
        for (const QString &t : std::as_const(m_timedNotes))
            m_inspector->messageLine()->withdraw(t);
    m_timedNotes.clear();
    if (m_panes[0])
        m_panes[0]->footerStatus()->clearNote();
    m_footerStanding = false;
    placeStanding(); // (another standing text, Read Aloud's, comes back)
}

// 0.103.1 (item 225): Read Aloud's lasting status ("Preparing Voice", "Playing Voice"; "" when it ends)
void MainWindow::setReadAloudStatus(const QString &text) { setStanding(QStringLiteral("readAloud"), text); }
QString MainWindow::readAloudStatus() const
{
    for (const auto &s : m_standing)
        if (s.first == QLatin1String("readAloud"))
            return s.second;
    return QString();
}

MessageLine *MainWindow::messageLine() const
{
    if (MessageLine *l = statusLine()) // (0.103.1, item 227)
        return l;
    return m_binder ? m_binder->messageLine() : nullptr;
}

MessageLine *MainWindow::modelLine() const
{
    if (m_inspector && m_inspector->messageLine() && m_inspector->isVisibleTo(window()))
        return m_inspector->messageLine();
    return messageLine();
}

void MainWindow::showModelMessage(const QString &text, int ms)
{
    if (MessageLine *l = modelLine())
        l->post(text, ms);
}

void MainWindow::showMessage(const QString &text, int ms, const QString &linkText, std::function<void()> action, const QString &tip)
{
    if (MessageLine *l = messageLine())
        l->post(text, ms, linkText, std::move(action), tip);
}

QString MainWindow::statusNote() const
{
    for (const auto &s : m_standing)
        if (s.first == QLatin1String("note"))
            return s.second;
    if (MessageLine *l = statusLine(); l && !l->shownText().isEmpty() && m_timedNotes.contains(l->shownText()))
        return l->shownText(); // (the window's own note; the messages of the binder and the tools are not notes)
    return m_panes[0] ? m_panes[0]->footerStatus()->noteText() : QString();
}

void MainWindow::showStatusNote(const QString &text, int ms, const QString &actionText, std::function<void()> action)
{
    if (MessageLine *l = statusLine()) {
        for (const QString &t : std::as_const(m_timedNotes))
            l->withdraw(t);
        m_timedNotes = {text};
        l->postNow(text, ms, actionText, std::move(action));
    } else if (m_panes[0])
        m_panes[0]->footerStatus()->showNote(text, ms, actionText, std::move(action));
}

void MainWindow::updateSaveState()
{
    if (!m_panes[0])
        return;
    FooterStatus *fs = m_panes[0]->footerStatus();
    if (!m_project) {
        fs->clearSave();
        fs->clearNote();
        setWindowModified(false);
        return;
    }
    QString text, tip;
    FooterStatus::Kind kind = FooterStatus::Saved;
    if (m_saveFailedSince.isValid()) {
        text = tr("Not saved: the last save failed at %1").arg(QLocale().toString(m_saveFailedSince.time(), QStringLiteral("HH:mm")));
        tip = tr("The latest changes are only in this window. The program tries to save them again by itself.\n%1")
                  .arg(m_lastSaveError);
        kind = FooterStatus::Failed;
    } else if (m_project->hasUnsavedChanges()) {
        text = tr("Not saved yet");
        tip = tr("The latest changes are saved within a few seconds.");
        kind = FooterStatus::Pending;
    } else {
        text = tr("Saved");
        tip = tr("All changes are saved.");
    }
    fs->setSave(text, tip, kind);
    setWindowModified(m_saveFailedSince.isValid());
}

void MainWindow::noteSaveFailed(const QString &err, bool notice)
{
    const bool first = !m_saveFailedSince.isValid();
    if (first)
        m_saveFailedSince = QDateTime::currentDateTime();
    m_lastSaveError = err;
    m_lastSaveKind = failure::last();   // 0.92.0: what kind of failure the save noted (FailureKind.h)
    updateSaveState();
    // a new attempt by itself: every 15 s for 2 minutes, then every minute, until a save works
    if (!m_saveRetry->isActive())
        m_saveRetry->start(m_saveFailedSince.secsTo(QDateTime::currentDateTime()) < 120 ? 15000 : 60000);
    // the notice: at once, then again after 5 minutes of failing (it never takes the keyboard)
    if (!notice || m_saveNotice)
        return;
    if (!first && m_saveNoticeShown.isValid() && m_saveNoticeShown.secsTo(QDateTime::currentDateTime()) < 300)
        return;
    m_saveNoticeShown = QDateTime::currentDateTime();
    const QStringList titles = m_project ? m_project->unsavedTitles(8) : QStringList();
    // 0.81.0 (audit of 0.80.0, S-08): the plain reason and the documents first; the paths and the system's own words
    // are in the details (before, the reason was hidden in two full paths and the name of a temporary file)
    QString text = tr("Your latest changes could not be saved. %1").arg(plainSaveReason(err, m_lastSaveKind));
    if (!titles.isEmpty())
        text += QStringLiteral("\n\n") + tr("Not saved: %1.").arg(titles.join(QLatin1String(", ")));
    // 0.81.0 (audit of 0.80.0, S-12): a save of new word counts only (found at the opening, or while typing)
    if (m_project && m_project->lastFailureWithoutChanges() && titles.isEmpty())
        text = tr("The project file could not be updated with the new word counts. %1 Nothing you wrote is lost: your "
                  "texts are on the disk, only the counts in the project file are older.")
                   .arg(plainSaveReason(err, m_lastSaveKind));
    text += QStringLiteral("\n\n")
            + tr("The program tries again by itself, and the status bar shows \"Not saved\" until a save works. Check "
                 "that the disk is not full and the project folder is writable, or save the texts into another folder.");
    auto *box = new QMessageBox(QMessageBox::Warning, tr("Saving Failed"), text, QMessageBox::NoButton, this);
    box->setObjectName(QStringLiteral("saveFailedNotice"));
    box->setDetailedText(err);
    box->setAttribute(Qt::WA_DeleteOnClose);
    QPushButton *ok = box->addButton(QMessageBox::Ok);
    QPushButton *elsewhere = box->addButton(tr("Save Texts Elsewhere..."), QMessageBox::ActionRole);
    elsewhere->setObjectName(QStringLiteral("saveFailedElsewhere"));
    elsewhere->setAutoDefault(false);
    box->setDefaultButton(ok);
    box->setEscapeButton(ok);
    connect(elsewhere, &QPushButton::clicked, this, &MainWindow::saveTextsElsewhere);
    m_saveNotice = box;
    // 0.81.0 (audit of 0.80.0, S-08): in the window's lower right corner, not over the middle of the text
    placeBesideText(box);
    // 0.70.0 (audit A S-01, B U-2): not modal and without taking the keyboard, so the next typed key goes
    // into the text and does not close the notice unread
    showWithoutTakingKeys(box, ok);
    // (a message box takes its final size only when it is shown: placed again then)
    QTimer::singleShot(0, box, [this, box] { placeBesideText(box); });
}

// 0.92.0 (audit finding QBA-F06): the kind noted where the write failed decides; the words of the error text only
// when no kind is known (they are English, and a system can word its errors in another language)
QString MainWindow::plainSaveReason(const QString &err, failure::Kind kind)
{
    switch (kind) {
    case failure::Kind::DiskFull: return tr("The disk is full.");
    case failure::Kind::ReadOnly: return tr("The drive of the project can only be read (write-protected, or mounted for reading only).");
    case failure::Kind::NoRights: return tr("The program may not write into the project folder.");
    case failure::Kind::DriveError: return tr("The drive reported an error: it may be failing, or it was removed.");
    case failure::Kind::FolderGone: return tr("The project folder is not there any more (renamed, moved, or its drive is not connected).");
    case failure::Kind::JournalInTheWay:
        return tr("The journal of an earlier save is in the way and could not be moved aside; nothing was written. The message "
                  "below names the file.");
    case failure::Kind::None: break;
    }
    return plainSaveReason(err);
}

QString MainWindow::plainSaveReason(const QString &err)
{
    const QString e = err.toLower();
    if (e.contains(QLatin1String("no space left")) || e.contains(QLatin1String("disk full")) || e.contains(QLatin1String("quota")))
        return tr("The disk is full.");
    if (e.contains(QLatin1String("read-only file system")))
        return tr("The drive of the project can only be read (write-protected, or mounted for reading only).");
    if (e.contains(QLatin1String("permission denied")) || e.contains(QLatin1String("access is denied")))
        return tr("The program may not write into the project folder.");
    if (e.contains(QLatin1String("input/output error")))
        return tr("The drive reported an error: it may be failing, or it was removed.");
    if (e.contains(QLatin1String("no longer at")))
        return tr("The project folder is not there any more (renamed, moved, or its drive is not connected).");
    return tr("The files could not be written.");
}

void MainWindow::placeBesideText(QWidget *notice)
{
    notice->ensurePolished();
    notice->adjustSize();
    const QRect g = frameGeometry();
    const int bottom = g.bottom() - 16;
    QPoint at(g.right() - notice->frameGeometry().width() - 16, bottom - notice->frameGeometry().height());
    if (QScreen *s = screen()) {
        const QRect a = s->availableGeometry();
        at.setX(qBound(a.left(), at.x(), qMax(a.left(), a.right() - notice->width())));
        at.setY(qBound(a.top(), at.y(), qMax(a.top(), a.bottom() - notice->height())));
    }
    notice->move(at); // (a Wayland desktop may still place it as it likes)
}

void MainWindow::noteSaved()
{
    if (!m_saveFailedSince.isValid())
        return;
    if (m_project && m_project->hasUnsavedExtra())
        return; // a board still waits
    m_saveFailedSince = QDateTime();
    m_lastSaveError.clear();
    m_saveRetry->stop();
    if (m_saveNotice)
        m_saveNotice->close();
    showStatusNote(tr("Saved again: all changes are on the disk."), 10000);
    updateSaveState();
}

void MainWindow::retrySave()
{
    if (!m_project || !m_saveFailedSince.isValid())
        return;
    QString err;
    const bool boards = mindmaps::saveAll(m_project.get(), &err);
    QString err2;
    const bool texts = m_project->save(&err2);
    if (boards && texts) {
        noteSaved();
        return;
    }
    noteSaveFailed(!err2.isEmpty() ? err2 : err);
}

void MainWindow::saveTextsElsewhere()
{
    if (!m_project)
        return;
    const QString parent = QFileDialog::getExistingDirectory(this, tr("Save the Texts Not Saved Into"), QDir::homePath());
    if (parent.isEmpty())
        return;
    tellEmergencyCopy(m_project->makeEmergencyCopy(parent), tr("Save Texts Elsewhere"),
                      tr("The project stays open; the program keeps trying to save it in its own folder."));
}

void MainWindow::tellEmergencyCopy(const EmergencyReport &rep, const QString &title, const QString &tail)
{
    QString text = Project::emergencyText(rep);
    if (!rep.dir.isEmpty())
        text += QStringLiteral("\n\n") + tail;
    else if (!rep.nothingToWrite)
        text = tr("The texts could not be written there either: %1").arg(rep.reason.isEmpty() ? tr("nothing to write") : rep.reason);
    m_lastEmergencyCopyText = text;
    // an incomplete copy is headed as incomplete and never looks like a done one (0.93.0)
    QMessageBox box(rep.complete() || rep.dir.isEmpty() || rep.nothingToWrite ? QMessageBox::Information : QMessageBox::Warning,
                    rep.complete() || rep.dir.isEmpty() || rep.nothingToWrite ? title : tr("%1: Copy Incomplete").arg(title), text, QMessageBox::Ok, this);
    box.setObjectName(QStringLiteral("emergencyCopyMessage"));
    box.exec();
}

MainWindow::~MainWindow()
{
    // 0.93.0 (Android's system test, a crash at the window's end): the keyboard focus changes while the window's own
    // widgets are deleted (after this body, with the members already gone), and the application's focus signal then
    // reached the undo watcher of a window half destroyed. Every connection to the application's signals is cut first.
    DocumentStore::setUnlockHandler(nullptr);
    m_ending = true;
    for (const QMetaObject::Connection &c : std::as_const(m_focusLinks))
        disconnect(c);
    m_focusLinks.clear();
    if (m_focusLine)
        m_focusLine->stopListening(); // 0.99.0: the focus line is a child that is deleted after this body
    for (const QMetaObject::Connection &c : std::as_const(m_undoWatch))
        disconnect(c);
    m_undoWatch.clear();
    if (m_undoNamesTimer)
        m_undoNamesTimer->stop();
    disconnect(qApp, nullptr, this, nullptr);
    disconnect(&AppSettings::instance(), nullptr, this, nullptr);
    disconnect(&layouts::Notifier::instance(), nullptr, this, nullptr);
    disconnect(&zoom::notifier(), nullptr, this, nullptr);
    disconnect(&theme::Notifier::instance(), nullptr, this, nullptr);
    // The project goes away with the members below: its documents leave the editors, which
    // report a moved cursor or a changed selection. The window, half gone by then, must not
    // answer them (seen when a window with an open project and the cursor inside a text is
    // deleted without being closed first, 0.40.1).
    for (EditorPane *p : std::as_const(m_panes))
        disconnect(p, nullptr, this, nullptr);
    if (toolhost::host().mainWindow() == this)
        toolhost::host().setWindow(nullptr);
    // players inside the window go away after this window's members
    disconnect(&playback::hub(), nullptr, this, nullptr);
    // 0.103.1 (item 225): Read Aloud's controller (a child, deleted after this body) ends a reading and says so; the inspector hides
    if (m_readAloud)
        disconnect(m_readAloud, nullptr, this, nullptr);
    if (m_inspector)
        m_inspector->removeEventFilter(this);
}

void MainWindow::connectPane(EditorPane *p)
{
    connect(p->ruler(), &Ruler::paragraphDialogRequested, this, [this, p] {
        if (TextEditor *e = p->currentEditor()) {
            showParagraphDialog(e);
            updateFormatBar();
        }
    });
    connect(p, &EditorPane::activated, this, &MainWindow::setActivePane);
    connect(p, &EditorPane::currentItemChanged, this, [this](EditorPane *pane) {
        if (pane == m_active) {
            refreshInspector();
            updateFormatBar();
            refreshStatusBox(); // (0.106.0: also a document opened by a link or the history; the box and its turned button)
        }
        keepOpenDocuments();
    });
    connect(p, &EditorPane::viewChanged, this, [this](EditorPane *pane) {
        if (pane == m_active) {
            updateViewButtons();
            refreshInspector();
            updateActions();
        }
    });
    connect(p, &EditorPane::selectionChanged, this, [this](EditorPane *pane) {
        if (pane == m_active)
            updateActions();
    });
    connect(p, &EditorPane::cursorMoved, this, [this](TextEditor *) {
        updateFormatBar();
        refreshInspector();
    });
    connect(p, &EditorPane::targetsRequested, this, [this] { a[QStringLiteral("targets")]->trigger(); });
    connect(p, &EditorPane::splitButtonClicked, this, [this](EditorPane *, bool alt) {
        if (isSplit())
            setSplit(m_editorSplit->orientation(), false);
        else
            setSplit(alt ? Qt::Horizontal : Qt::Vertical, true);
    });
    connect(p, &EditorPane::linkActivated, this, &MainWindow::openLink);
    connect(p, &EditorPane::noteClicked, this, [this](const QString &id) {
        m_inspector->showTab(Inspector::Comments);
        m_inspector->focusNote(id);
        if (!m_inspector->isVisible()) {
            m_inspector->show();
            a[QStringLiteral("showInspector")]->setChecked(true);
        }
    });
    connect(p, &EditorPane::itemContextMenuRequested, this,
            [this](EditorPane *pane, const QPoint &pos) {
                setActivePane(pane);
                showItemContextMenu(pos, int(pane->mode() == ViewMode::Outliner ? lookmenu::Part::Outliner
                                                                                 : lookmenu::Part::Corkboard));
            });
    connect(p, &EditorPane::deleteRequested, this, [this](EditorPane *pane) {
        setActivePane(pane);
        a[QStringLiteral("trash")]->trigger();
    });
    connect(p, &EditorPane::newItemRequested, this, [this](EditorPane *pane) {
        setActivePane(pane);
        a[QStringLiteral("newText")]->trigger();
    });
    connect(p, &EditorPane::filesDropped, this, [this](BinderItem *container, int row, const QList<QUrl> &urls) {
        importDropped(container, row, urls, false); // the corkboard or outliner stays as it is
    });
    connect(p, &EditorPane::openInOtherRequested, this, [this](EditorPane *pane, const QList<BinderItem *> &items) {
        EditorPane *o = otherPane(pane);
        if (o && o->isVisible() && !o->isLocked())
            o->showItems(items);
    });
    connect(p, &EditorPane::headerMenuRequested, this, &MainWindow::showHeaderMenu);
    connect(p, &EditorPane::itemsDroppedOnHeader, this, [this](EditorPane *pane, const QList<BinderItem *> &items, bool alt) {
        setActivePane(pane);
        if (alt)
            pane->openCopyholder(items.first()); // Alt+drag: show it beside what the editor has
        else
            loadInPane(pane, items);
    });
    connect(p, &EditorPane::quickReferenceRequested, this, &MainWindow::openQuickReference);
    connect(p, &EditorPane::copyholderChanged, this, [this] { updateActions(); });
    connect(p, &EditorPane::navigateSibling, this, [this](EditorPane *pane, bool next) {
        setActivePane(pane);
        a[next ? QStringLiteral("nextDoc") : QStringLiteral("prevDoc")]->trigger();
    });
    // a double-click beside the text: Reveal in Binder for the document beside it (0.60.3)
    connect(p, &EditorPane::revealRequested, this, [this](EditorPane *pane) {
        setActivePane(pane);
        a[QStringLiteral("reveal")]->trigger();
    });
}

// ------------------------------------------------------------------ actions

void MainWindow::createActions()
{
    auto act = [this](const QString &key, const QString &text, const QString &icon = QString(),
                      const QKeySequence &ks = QKeySequence()) {
        auto *ac = new QAction(text, this);
        ac->setObjectName(key);
        {
            // text for toolbar buttons: without "&" and without the "…" of commands that ask first
            QString plain = text;
            plain.remove(QLatin1Char('&'));
            if (plain.endsWith(QChar(0x2026)))
                plain.chop(1);
            ac->setIconText(plain);
        }
        if (!icon.isEmpty())
            ac->setIcon(icons::action(icon));
        if (!ks.isEmpty())
            ac->setShortcut(ks);
        undonames::nameStepsOf(ac); // 0.90.1 (UR-12): the undo step it makes is named after it
        a.insert(key, ac);
        addAction(ac);
        return ac;
    };
    auto withProject = [this](auto fn) {
        return [this, fn]() {
            if (m_project)
                fn();
        };
    };

    // ---- file
    connect(act(QStringLiteral("newProject"), tr("&New Project…"), QStringLiteral("document-new"),
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N)),
            &QAction::triggered, this, [this] { showStartDialog(false); });
    connect(act(QStringLiteral("openProject"), tr("Open Pro&ject…"), QStringLiteral("document-open"), QKeySequence::Open),
            &QAction::triggered, this, [this] {
                const QString f = QFileDialog::getOpenFileName(this, tr("Open Project"), AppSettings::instance().lastProjectDir,
                                                               projectFileFilter());
                if (!f.isEmpty())
                    openProject(f);
            });
    connect(act(QStringLiteral("importScrivener"), tr("Import &Scrivener Project…"), QStringLiteral("document-import")),
            &QAction::triggered, this, [this] {
                auto p = runScrivenerImport(this, a[QStringLiteral("importScrivener")]->data().toString());
                if (p)
                    adoptProject(std::move(p), true);
            });
    // File > Save As (0.93.0: in place of the menu Project Format) and the copies of File > Export
    connect(act(QStringLiteral("saveAs"), tr("Save &As…"), QStringLiteral("qb-save-as"), // (blue, item 182)
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)),
            &QAction::triggered, this, withProject([this] { saveProjectAs(); }));
    a[QStringLiteral("saveAs")]->setToolTip(
        tr("Save the project under another name or in another place, in Scrivener 3 format or in %1's own format; "
           "the window works on the new project from then on")
            .arg(QStringLiteral(QB_APP_NAME)));
    connect(act(QStringLiteral("saveCopyScrivener"), tr("Save a Copy as Scrivener Project…"), QStringLiteral("document-export")),
            &QAction::triggered, this, withProject([this] { saveCopyAsScrivener(); }));
    connect(act(QStringLiteral("saveCopyQuillbinder"), tr("Save a Copy as %1 Project…").arg(QStringLiteral(QB_APP_NAME)),
                QStringLiteral("document-export")),
            &QAction::triggered, this, withProject([this] { saveCopyAsQuillbinder(); }));
    connect(act(QStringLiteral("closeProject"), tr("&Close Project"), QStringLiteral("document-close"), QKeySequence::Close),
            &QAction::triggered, this, [this] {
                closeProject();
                showStartDialog(true);
            });
    connect(act(QStringLiteral("save"), tr("&Save"), QStringLiteral("qb-save"), QKeySequence::Save),
            &QAction::triggered, this, withProject([this] { manualSave(); }));
    connect(act(QStringLiteral("saveTemplate"), tr("Save as &Template…")), &QAction::triggered, this, withProject([this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Save as Template"), tr("Template name:"), QLineEdit::Normal,
                                                   m_project->title(), &ok);
        if (!ok || name.trimmed().isEmpty())
            return;
        const QString cat = QInputDialog::getItem(this, tr("Save as Template"), tr("Category:"), templates::categories(),
                                                  3, true, &ok);
        if (!ok)
            return;
        const QString desc = QInputDialog::getText(this, tr("Save as Template"), tr("Description:"), QLineEdit::Normal,
                                                   QString(), &ok);
        QString err;
        if (templates::saveAsTemplate(m_project.get(), name.trimmed(), cat, desc, &err))
            QMessageBox::information(this, tr("Save as Template"), tr("The template \"%1\" is now available under File ▸ New Project.").arg(name));
        else
            QMessageBox::warning(this, tr("Save as Template"), err);
    }));
    // 0.90.1 (UR-07): Ctrl+Shift+B
    connect(act(QStringLiteral("backupNow"), tr("Back Up &Now"), QStringLiteral("document-save-all"),
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B)),
            &QAction::triggered,
            this, withProject([this] { backupNow(false); }));
    connect(act(QStringLiteral("backupTo"), tr("Back Up &To…")), &QAction::triggered, this,
            withProject([this] { backupNow(true); }));
    connect(act(QStringLiteral("showBackups"), tr("Show Backup Folder")), &QAction::triggered, this, [this] {
        if (!backupFolderReady(AskFolder::Always, false))
            return; // W4b: the portable program has no backup folder yet
        const QString d = AppSettings::instance().backupDir.isEmpty() ? backup::defaultDirectory() : AppSettings::instance().backupDir;
        // 0.91.0: every project's backups are straight in the backup folder (0.70.0 to 0.90.4 showed the open
        // project's own folder inside it)
        QDir().mkpath(d);
        QDesktopServices::openUrl(QUrl::fromLocalFile(d));
    });
    // 0.70.0 (audit A U-05): backups restored by the program
    // (0.113.0: also without a project: a backup from another device, with its recovery sheet)
    connect(act(QStringLiteral("restoreBackup"), tr("&Restore From Backup…")), &QAction::triggered, this, [this] { restoreBackup(); });
    // 0.93.0: the backups of the project's own folder of 0.70.0 to 0.90.4 into the backup folder
    connect(act(QStringLiteral("moveOldBackups"), tr("Move &Old Backups Into the Backup Folder…")), &QAction::triggered, this,
            withProject([this] { moveOldBackups(); }));
    a[QStringLiteral("moveOldBackups")]->setEnabled(false); // on, and in the menu, when that opens and an old folder holds backups
    a[QStringLiteral("moveOldBackups")]->setVisible(false);
    connect(act(QStringLiteral("importFiles"), tr("Import &Files…"), QStringLiteral("document-import"),
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I)),
            &QAction::triggered, this, withProject([this] { importFiles(); }));
    connect(act(QStringLiteral("importWebPage"), tr("Import &Web Page…"), QStringLiteral("text-html")),
            &QAction::triggered, this, withProject([this] { importWebPage(); }));
    connect(act(QStringLiteral("importSplit"), tr("&Import and Split…")), &QAction::triggered, this, withProject([this] {
        ImportSplitDialog dlg(m_project.get(), this);
        if (dlg.exec() != QDialog::Accepted || dlg.file().isEmpty())
            return;
        int row = -1;
        BinderItem *parent = insertionPoint(&row);
        if (!parent->isFolder() && !m_project->isInDraft(parent))
            parent = m_project->draft();
        QString err;
        QStringList warnings;
        importer::HeadingSplitOptions ho;
        ho.heading2Folder = dlg.heading2Folder();
        ho.firstLineIsTitle = dlg.firstLineIsTitle();
        const auto items = dlg.atHeadings() ? importer::importAtHeadings(m_project.get(), dlg.file(), ho, parent, row, &err, &warnings)
                                            : importer::importAndSplit(m_project.get(), dlg.file(), dlg.separator(),
                                                                       dlg.firstLineIsTitle(), parent, row, &err, &warnings);
        if (items.isEmpty()) {
            QMessageBox::warning(this, tr("Import and Split"), err.isEmpty() ? tr("Nothing was imported.") : err);
        } else {
            m_binder->select(items, true);
            if (!warnings.isEmpty())
                QMessageBox::information(this, tr("Import and Split"), warnings.join(QLatin1Char('\n')));
        }
    }));
    connect(act(QStringLiteral("exportFiles"), tr("&Export Files…"), QStringLiteral("document-export")),
            &QAction::triggered, this, withProject([this] { exportItems(m_project.get(), actionItems(), this); }));
    connect(act(QStringLiteral("compile"), tr("Compi&le…"), QStringLiteral("document-export"),
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E)),
            &QAction::triggered, this, withProject([this] {
                m_project->save();
                CompileDialog dlg(m_project.get(), this);
                dlg.exec();
            }));
    // 0.114.0: ... of a project that is not open: it is opened for it, and an encrypted one asks for what opens it
    connect(act(QStringLiteral("checkOtherProject"), tr("Chec&k and Clean Up a Project…"), QStringLiteral("edit-find")),
            &QAction::triggered, this, [this] { showStartDialog(true, true); });
    a[QStringLiteral("checkOtherProject")]->setToolTip(tr("Choose a project; %1 opens it, asks for the six words of its recovery sheet when it needs them, and shows what can be cleaned up").arg(QStringLiteral(QB_APP_NAME)));
    connect(act(QStringLiteral("convertFile"), tr("Convert &Markdown ⇄ RTF File…"), QStringLiteral("view-refresh")),
            &QAction::triggered, this, [this] { convertFileTool(); });
    connect(act(QStringLiteral("printSettings"), tr("Print Settin&gs…"), QStringLiteral("printer")), &QAction::triggered,
            this, withProject([this] { showPrintSettings(); }));
    a[QStringLiteral("printSettings")]->setToolTip(tr("Paper, header and footer, and how texts, index cards and the outliner are printed"));
    connect(act(QStringLiteral("printPreview"), tr("Print Pre&view"), QStringLiteral("document-print-preview")),
            &QAction::triggered, this, [this] { printPreview(); });
    connect(act(QStringLiteral("print"), tr("&Print Current Document…"), QStringLiteral("document-print"), QKeySequence::Print),
            &QAction::triggered, this, [this] { printDocument(); });
    a[QStringLiteral("print")]->setToolTip(tr("Prints what the editor shows: the text, the index cards of the corkboard, "
                                             "the outliner, a picture or a PDF file"));
    connect(act(QStringLiteral("options"), tr("&Options…"), QStringLiteral("configure"), QKeySequence(Qt::CTRL | Qt::Key_Comma)),
            &QAction::triggered, this, [this] { OptionsDialog::run(this); });
    connect(act(QStringLiteral("quit"), tr("E&xit"), QStringLiteral("application-exit"), QKeySequence::Quit),
            &QAction::triggered, this, &QWidget::close);

    // ---- themes (View > Theme)
    connect(act(QStringLiteral("themeSave"), tr("&Save Current Look as Theme…"), QStringLiteral("document-save-as")),
            &QAction::triggered, this, [this] { themeui::saveCurrentLook(this); });
    connect(act(QStringLiteral("themeImport"), tr("&Import Theme…"), QStringLiteral("document-import")), &QAction::triggered,
            this, [this] {
                const QString id = themeui::importFromFile(this);
                if (id.isEmpty())
                    return;
                theme::Theme t;
                theme::load(id, &t);
                if (ask::question(this, tr("Import Theme"), tr("The theme “%1” was added. Use it now?").arg(t.name), QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes)
                    == QMessageBox::Yes)
                    themeui::choose(this, id);
            });
    connect(act(QStringLiteral("themeManage"), tr("&Manage Themes…")), &QAction::triggered, this, [this] {
        ThemeManagerDialog dlg(this);
        dlg.exec();
    });
    connect(act(QStringLiteral("themeCustomize"), tr("&Colors and Fonts…"), QStringLiteral("preferences-desktop-color")),
            &QAction::triggered, this, [this] { OptionsDialog::run(this, {}, OptionsDialog::Appearance); });

    // ---- edit (routed to the focused text widget)
    auto route = [](auto textEditFn, auto plainFn, auto lineFn) {
        return [=]() {
            QWidget *fw = QApplication::focusWidget();
            if (auto *te = qobject_cast<QTextEdit *>(fw))
                textEditFn(te);
            else if (auto *pe = qobject_cast<QPlainTextEdit *>(fw))
                plainFn(pe);
            else if (auto *le = qobject_cast<QLineEdit *>(fw))
                lineFn(le);
        };
    };
    // 0.94.0: with the keyboard in the binder, Undo and Redo work on the binder's own steps (Group, Sheet to Object)
    connect(act(QStringLiteral("undo"), tr("&Undo"), QStringLiteral("edit-undo"), QKeySequence::Undo), &QAction::triggered, this,
            [this, text = route([](QTextEdit *e) { e->undo(); }, [](QPlainTextEdit *e) { e->undo(); }, [](QLineEdit *e) { e->undo(); })] {
                if (binderHasKeyboard())
                    binderUndo();
                else
                    text();
            });
    connect(act(QStringLiteral("redo"), tr("&Redo"), QStringLiteral("edit-redo"), QKeySequence::Redo), &QAction::triggered, this,
            [this, text = route([](QTextEdit *e) { e->redo(); }, [](QPlainTextEdit *e) { e->redo(); }, [](QLineEdit *e) { e->redo(); })] {
                if (binderHasKeyboard())
                    binderRedo();
                else
                    text();
            });
    connect(act(QStringLiteral("cut"), tr("Cu&t"), QStringLiteral("edit-cut"), QKeySequence::Cut), &QAction::triggered, this,
            route([](QTextEdit *e) { e->cut(); }, [](QPlainTextEdit *e) { e->cut(); }, [](QLineEdit *e) { e->cut(); }));
    connect(act(QStringLiteral("copy"), tr("&Copy"), QStringLiteral("edit-copy"), QKeySequence::Copy), &QAction::triggered,
            this, route([](QTextEdit *e) { e->copy(); }, [](QPlainTextEdit *e) { e->copy(); }, [](QLineEdit *e) { e->copy(); }));
    connect(act(QStringLiteral("paste"), tr("&Paste"), QStringLiteral("edit-paste"), QKeySequence::Paste), &QAction::triggered,
            this, route([](QTextEdit *e) { e->paste(); }, [](QPlainTextEdit *e) { e->paste(); }, [](QLineEdit *e) { e->paste(); }));
    connect(act(QStringLiteral("pastePlain"), tr("Paste and Match &Style"), QString(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V)),
            &QAction::triggered, this, [this] {
                if (TextEditor *e = editor())
                    e->pasteMatchingStyle();
            });
    // 0.60.1: text from a word processor or a web page with its fonts, sizes, colors and paragraphs
    connect(act(QStringLiteral("pasteKeep"), tr("Paste With &Formatting"), QString(),
                QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_V)),
            &QAction::triggered, this, [this] {
                if (TextEditor *e = editor())
                    e->pasteKeepingFormatting();
            });
    connect(act(QStringLiteral("selectAll"), tr("Select &All"), QStringLiteral("edit-select-all"), QKeySequence::SelectAll),
            &QAction::triggered, this,
            route([](QTextEdit *e) { e->selectAll(); }, [](QPlainTextEdit *e) { e->selectAll(); }, [](QLineEdit *e) { e->selectAll(); }));
    connect(act(QStringLiteral("find"), tr("&Find…"), QStringLiteral("edit-find"), QKeySequence::Find), &QAction::triggered,
            this, [this] { m_active->showFindBar(false); });
    connect(act(QStringLiteral("replace"), tr("Find &and Replace…"), QStringLiteral("edit-find-replace"),
                QKeySequence(Qt::CTRL | Qt::Key_H)),
            &QAction::triggered, this, [this] { m_active->showFindBar(true); });
    // 0.108.0 (item 363): while the binder shows the results of a project search and the editor's find bar is closed, F3 and
    // Shift+F3 go through the hits of all results, not only of the document shown
    connect(act(QStringLiteral("findNext"), tr("Find &Next"), QString(), QKeySequence(Qt::Key_F3)), &QAction::triggered, this, [this] {
        if (!m_active->findBarVisible() && m_binder->showsSearchResults())
            stepSearchHit(false);
        else
            m_active->findNext(false);
    });
    connect(act(QStringLiteral("findPrev"), tr("Find Pre&vious"), QString(), QKeySequence(Qt::SHIFT | Qt::Key_F3)),
            &QAction::triggered, this, [this] {
                if (!m_active->findBarVisible() && m_binder->showsSearchResults())
                    stepSearchHit(true);
                else
                    m_active->findNext(true);
            });
    connect(act(QStringLiteral("useSelectionForFind"), tr("Use &Selection for Find"), QString(), QKeySequence(Qt::CTRL | Qt::Key_E)),
            &QAction::triggered, this, [this] { m_active->useSelectionForFind(); });
    connect(act(QStringLiteral("projectReplace"), tr("Project &Replace…"), QStringLiteral("edit-find-replace")),
            &QAction::triggered, this, withProject([this] { projectReplace(); }));
    connect(act(QStringLiteral("findFormat"), tr("Find by For&matting…"), QStringLiteral("format-text-color"),
                QKeySequence(Qt::CTRL | Qt::Key_F3)),
            &QAction::triggered, this, withProject([this] { showFormatFind(); }));
    connect(act(QStringLiteral("findFormatNext"), tr("Find Next Formattin&g"), QString(), QKeySequence(Qt::CTRL | Qt::Key_G)),
            &QAction::triggered, this, withProject([this] { findFormatting(false); }));
    connect(act(QStringLiteral("findFormatPrev"), tr("Find Previous Formatting"), QString(),
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G)),
            &QAction::triggered, this, withProject([this] { findFormatting(true); }));
    connect(act(QStringLiteral("projectSearch"), tr("&Project Search…"), QStringLiteral("search"),
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F)),
            &QAction::triggered, this, withProject([this] {
                m_binder->show();
                a[QStringLiteral("showBinder")]->setChecked(true);
                // the search button shows the field, goes to it, and hides it when the keyboard is in it
                if (m_binder->isSearching() && m_binder->searchField()->hasFocus())
                    m_binder->hideSearch();
                else
                    m_binder->showSearch(true);
            }));
    connect(act(QStringLiteral("docLink"), tr("&Link to Document…"), QStringLiteral("insert-link"),
                QKeySequence(Qt::CTRL | Qt::Key_L)),
            &QAction::triggered, this, withProject([this] {
                TextEditor *e = editor();
                if (!e)
                    return;
                QStringList titles;
                QList<BinderItem *> items;
                for (BinderItem *it : m_project->allItems())
                    if (!it->isRootFolder() && !m_project->isInTrash(it)) {
                        QString path;
                        for (BinderItem *p = it->parent; p && p->parent; p = p->parent)
                            path.prepend(p->title + QStringLiteral(" › "));
                        titles << path + it->title;
                        items << it;
                    }
                bool ok = false;
                const QString t = QInputDialog::getItem(this, tr("Link to Document"), tr("Document:"), titles, 0, true, &ok);
                if (!ok)
                    return;
                const int i = titles.indexOf(t);
                if (i >= 0)
                    e->insertLink(QStringLiteral("qb://") + items[i]->id, items[i]->title);
            }));
    // a link to an object (0.20): a click on it shows the object in the inspector
    connect(act(QStringLiteral("objectLink"), tr("Link to &Object…"), QStringLiteral("qb-objects")), &QAction::triggered, this,
            withProject([this] {
                TextEditor *e = editor();
                if (!e)
                    return;
                const QString id = ObjectChooser::choose(m_project.get(), ObjectChooser::Objects, {}, {}, this, tr("Link to Object"));
                if (const objects::Object *o = id.isEmpty() ? nullptr : m_project->objects()->object(id))
                    e->insertLink(objects::linkTo(id), o->name);
            }));
    // the objects of the project (0.20): a window of their own, and their templates and colors
    connect(act(QStringLiteral("objectsWindow"), tr("&Objects"), QStringLiteral("qb-objects")), &QAction::triggered, this,
            withProject([this] {
                const QString cur = m_inspector->objectsPanel()->currentObject();
                if (ObjectsWindow *ow = ObjectsWindow::open(m_project.get(), cur, this))
                    shareShortcuts(ow); // Ctrl+B and the like in the text of objects (0.21.1)
            }));
    // 0.116.0: who appears where, the plot grid, the story timeline: one window with three views
    const auto storyView = [this, act, withProject](const QString &key, const QString &text, const QString &icon, story::StoryWindow::Tab tab) {
        connect(act(key, text, icon), &QAction::triggered, this, withProject([this, tab] { openStoryWindow(int(tab)); }));
    };
    storyView(QStringLiteral("storyAppears"), tr("W&ho Appears Where"), QStringLiteral("user-identity"), story::StoryWindow::AppearsTab);
    storyView(QStringLiteral("storyPlot"), tr("Plot &Grid"), QStringLiteral("qb-tables"), story::StoryWindow::PlotTab);
    storyView(QStringLiteral("storyTime"), tr("Stor&y Timeline"), QStringLiteral("view-time-schedule-baselined"), story::StoryWindow::TimeTab);
    connect(act(QStringLiteral("objectTemplates"), tr("&Object Templates and Colors…")), &QAction::triggered, this,
            withProject([this] { ObjectTemplatesDialog::run(m_project.get(), m_inspector->objectsPanel()->category(), this); }));
    connect(act(QStringLiteral("hyperlink"), tr("Insert &Web Link…"), QStringLiteral("insert-link")), &QAction::triggered, this,
            [this] {
                TextEditor *e = editor();
                if (!e)
                    return;
                bool ok = false;
                const QString url = QInputDialog::getText(this, tr("Insert Web Link"), tr("Address:"), QLineEdit::Normal,
                                                          QStringLiteral("https://"), &ok);
                if (ok && !url.trimmed().isEmpty())
                    e->insertLink(url.trimmed(), url.trimmed());
            });
    connect(act(QStringLiteral("moveUp"), tr("Move &Up"), QStringLiteral("arrow-up"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Up)),
            &QAction::triggered, this, [this] { moveSelection(0, -1); });
    connect(act(QStringLiteral("moveDown"), tr("Move &Down"), QStringLiteral("arrow-down"),
                QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Down)),
            &QAction::triggered, this, [this] { moveSelection(0, 1); });
    connect(act(QStringLiteral("moveLeft"), tr("Move &Left"), QStringLiteral("arrow-left"),
                QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Left)),
            &QAction::triggered, this, [this] { moveSelection(-1, 0); });
    connect(act(QStringLiteral("moveRight"), tr("Move &Right"), QStringLiteral("arrow-right"),
                QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Right)),
            &QAction::triggered, this, [this] { moveSelection(1, 0); });
    // 0.99.0: the menu names say the direction; the tooltips say what it does (0.94.0 had it in the names)
    a[QStringLiteral("moveLeft")]->setToolTip(tr("Out of the folder"));
    a[QStringLiteral("moveRight")]->setToolTip(tr("Into the item above"));

    // ---- view
    m_viewGroup = new QActionGroup(this);
    m_viewGroup->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    auto viewAct = [&](const QString &key, const QString &text, const QString &icon, const QKeySequence &ks, ViewMode mode) {
        QAction *ac = act(key, text, icon, ks);
        ac->setCheckable(true);
        m_viewGroup->addAction(ac);
        connect(ac, &QAction::triggered, this, [this, mode](bool checked) {
            if (!m_project || m_updatingUi)
                return;
            EditorPane *p = m_active;
            if (mode == ViewMode::Combined) {
                if (p->isGroup())
                    p->setViewMode(checked ? ViewMode::Combined : ViewMode::Single);
                else
                    p->setViewMode(ViewMode::Single);
            } else {
                if (checked)
                    p->setViewMode(mode);
                else
                    p->setViewMode(p->isGroup() && p->items().size() == 1 ? ViewMode::Single
                                   : p->isGroup()                         ? ViewMode::Combined
                                                                          : ViewMode::Single);
            }
            updateViewButtons();
        });
    };
    viewAct(QStringLiteral("viewText"), tr("&Combined Text / Document"), QStringLiteral("view-pim-journal"),
            QKeySequence(Qt::CTRL | Qt::Key_1), ViewMode::Combined);
    viewAct(QStringLiteral("viewCork"), tr("&Corkboard"), QStringLiteral("view-list-icons"), QKeySequence(Qt::CTRL | Qt::Key_2),
            ViewMode::Corkboard);
    viewAct(QStringLiteral("viewOutline"), tr("&Outliner"), QStringLiteral("view-list-details"),
            QKeySequence(Qt::CTRL | Qt::Key_3), ViewMode::Outliner);
    connect(act(QStringLiteral("noSplit"), tr("&No Split"), QStringLiteral("view-close")), &QAction::triggered, this,
            [this] { setSplit(Qt::Vertical, false); });
    connect(act(QStringLiteral("splitH"), tr("Split &Horizontally"), QStringLiteral("view-split-top-bottom")),
            &QAction::triggered, this, [this] { setSplit(Qt::Vertical, true); });
    connect(act(QStringLiteral("splitV"), tr("Split &Vertically"), QStringLiteral("view-split-left-right")),
            &QAction::triggered, this, [this] { setSplit(Qt::Horizontal, true); });
    QAction *sb = act(QStringLiteral("showBinder"), tr("S&how Binder"), QStringLiteral("view-list-tree"),
                      QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_B));
    sb->setCheckable(true);
    sb->setChecked(true);
    connect(sb, &QAction::toggled, m_binder, &QWidget::setVisible);
    // 0.94.0: the keys of the binder (Return makes a new document, Space opens a Quick Reference window)
    QAction *sk = act(QStringLiteral("binderScrivenerKeys"), tr("&Quick-Add Keys in the Binder"));
    sk->setCheckable(true);
    sk->setChecked(AppSettings::instance().binderScrivenerKeys); // (the setting's key keeps its old name)
    sk->setToolTip(tr("Return adds a new document below; Space opens a Quick Reference window"));
    sk->setStatusTip(tr("Return adds a new document below; Space opens a Quick Reference window"));
    connect(sk, &QAction::triggered, this, [](bool on) {
        AppSettings::instance().binderScrivenerKeys = on;
        AppSettings::instance().save();
    });
    QAction *si = act(QStringLiteral("showInspector"), tr("Show &Inspector"), QStringLiteral("dialog-information"),
                      QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_I));
    si->setCheckable(true);
    si->setChecked(true);
    connect(si, &QAction::toggled, m_inspector, &QWidget::setVisible);
    QAction *cols = act(QStringLiteral("showCollections"), tr("Sho&w Collections"), QStringLiteral("bookmarks"));
    cols->setCheckable(true);
    connect(cols, &QAction::toggled, m_binder, &BinderPanel::setCollectionsVisible);
    connect(act(QStringLiteral("composition"), tr("Focus &Mode"), QStringLiteral("view-fullscreen"),
                QKeySequence(Qt::Key_F11)),
            &QAction::triggered, this, [this] { enterComposition(); });
    QAction *pv = act(QStringLiteral("pageView"), tr("&Page View"), QStringLiteral("view-pages-continuous"));
    pv->setCheckable(true);
    pv->setToolTip(tr("Show the text on pages"));
    connect(pv, &QAction::triggered, this, [this](bool on) {
        if (m_project)
            m_project->docs()->setPageView(on);
        updateViewButtons();
    });
    connect(act(QStringLiteral("pageSetup"), tr("Paper Si&ze and Margins…"), QStringLiteral("page-simple")), &QAction::triggered,
            this, [this] { showPageSetup(); });
    a[QStringLiteral("pageSetup")]->setToolTip(tr("The papers of this project: for the pages on the screen, compiled files, and the printer"));
    QAction *tw = act(QStringLiteral("typewriter"), tr("&Typewriter Scrolling"), QString(),
                      QKeySequence(Qt::META | Qt::CTRL | Qt::Key_T));
    tw->setCheckable(true);
    connect(tw, &QAction::toggled, this, [this](bool on) {
        AppSettings::instance().typewriterScrolling = on;
        AppSettings::instance().save();
        for (EditorPane *p : m_panes)
            p->textView()->setTypewriter(on);
    });
    QAction *titles = act(QStringLiteral("scrivTitles"), tr("Show Titles in &Combined Text"));
    titles->setCheckable(true);
    connect(titles, &QAction::toggled, this, [this](bool on) {
        if (m_updatingUi)
            return;
        AppSettings::instance().showTitlesInCombined = on;
        AppSettings::instance().save();
        for (EditorPane *p : m_panes)
            if (p->mode() == ViewMode::Combined)
                p->showItems(p->items(), false, int(ViewMode::Combined));
    });
    QAction *fixed = act(QStringLiteral("fixedWidth"), tr("Fixed &Width Editor"));
    fixed->setCheckable(true);
    connect(fixed, &QAction::toggled, this, [this](bool on) {
        if (m_updatingUi)
            return;
        AppSettings::instance().fixedWidth = on;
        AppSettings::instance().save();
        for (EditorPane *p : m_panes)
            p->textView()->applySettings();
    });
    connect(act(QStringLiteral("zoomIn"), tr("Zoom I&n"), QStringLiteral("zoom-in"), QKeySequence::ZoomIn),
            &QAction::triggered, this, withProject([this] { m_project->docs()->setZoom(m_project->docs()->zoom() + 0.1); }));
    connect(act(QStringLiteral("zoomOut"), tr("&Zoom Out"), QStringLiteral("zoom-out"), QKeySequence::ZoomOut),
            &QAction::triggered, this, withProject([this] { m_project->docs()->setZoom(m_project->docs()->zoom() - 0.1); }));
    // 0.21: back to the default text zoom of File > Options > Editing, and the inspector's zoom per tab
    connect(act(QStringLiteral("zoomReset"), tr("&Reset Zoom"), QStringLiteral("zoom-original"), QKeySequence(Qt::CTRL | Qt::Key_0)),
            &QAction::triggered, this, withProject([this] { m_project->docs()->setZoom(zoom::defaultFactor(QLatin1String(zoom::kEditor))); }));
    QAction *perTab = act(QStringLiteral("zoomInspectorPerTab"), tr("Zoom Insp&ector Tabs Separately"));
    perTab->setCheckable(true);
    perTab->setChecked(zoom::perTab());
    connect(perTab, &QAction::toggled, this, [](bool on) { zoom::setPerTab(on); });
    connect(&zoom::notifier(), &zoom::Notifier::modeChanged, perTab, [perTab] {
        const QSignalBlocker b(perTab);
        perTab->setChecked(zoom::perTab());
    });
    QAction *stamps = act(QStringLiteral("stamps"), tr("Status &Stamps"));
    stamps->setCheckable(true);
    connect(stamps, &QAction::toggled, this, [this](bool on) {
        if (m_updatingUi)
            return;
        AppSettings::instance().showStatusStamps = on;
        AppSettings::instance().save();
        for (EditorPane *p : m_panes)
            p->corkboard()->viewport()->update();
    });
    QAction *tint = act(QStringLiteral("tintCards"), tr("Label Color in &Index Cards"));
    tint->setCheckable(true);
    connect(tint, &QAction::toggled, this, [this](bool on) {
        if (m_updatingUi)
            return;
        AppSettings::instance().tintCardsWithLabel = on;
        AppSettings::instance().save();
        for (EditorPane *p : m_panes)
            p->corkboard()->rebuild();
    });
    QAction *fb = act(QStringLiteral("showFormatBar"), tr("Show &Format Bar"));
    fb->setCheckable(true);
    fb->setChecked(true);

    // ---- project
    connect(act(QStringLiteral("newText"), tr("New &Text"), QStringLiteral("document-new"), QKeySequence::New),
            &QAction::triggered, this, withProject([this] { newItem(ItemType::Text); }));
    connect(act(QStringLiteral("newFolder"), tr("New &Folder"), QStringLiteral("folder-new"),
                QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_N)),
            &QAction::triggered, this, withProject([this] { newItem(ItemType::Folder); }));
    connect(act(QStringLiteral("projectSettings"), tr("Project &Settings…"), QStringLiteral("document-properties")),
            &QAction::triggered, this, withProject([this] {
                ProjectSettingsDialog dlg(m_project.get(), 0, this);
                dlg.exec();
            }));
    // the project's settings in a file of their own, and back (0.40.2)
    connect(act(QStringLiteral("settingsExport"), tr("Sa&ve Project Settings to File…"), QStringLiteral("document-export")),
            &QAction::triggered, this, withProject([this] { exportProjectSettings(); }));
    connect(act(QStringLiteral("settingsImport"), tr("&Load Project Settings From File…"), QStringLiteral("document-import")),
            &QAction::triggered, this, withProject([this] { importProjectSettings(); }));
    connect(act(QStringLiteral("targets"), tr("&Project Targets…"), QStringLiteral("flag"),
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T)),
            &QAction::triggered, this, withProject([this] {
                auto *d = new TargetsDialog(m_project.get(), this);
                d->show();
            }));
    connect(act(QStringLiteral("keywords"), tr("Project &Keywords…"), QStringLiteral("tag"),
                QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_K)),
            &QAction::triggered, this, withProject([this] {
                auto *d = new KeywordsDialog(m_project.get(), this);
                d->setSelectionProvider([this] { return actionItems(); });
                connect(d, &KeywordsDialog::searchRequested, this, [this](const QString &k) {
                    SearchQuery q;
                    q.text = k;
                    q.inTitle = q.inText = q.inSynopsis = q.inNotes = q.inCustom = false;
                    q.inKeywords = true;
                    q.exactPhrase = true;
                    m_binder->show();
                    m_binder->showSearch(false);
                    m_binder->runSearch(q);
                });
                d->show();
            }));
    connect(act(QStringLiteral("statistics"), tr("P&roject Statistics"), QStringLiteral("view-statistics")),
            &QAction::triggered, this, withProject([this] {
                // 0.90.1 (the usability review of 0.90.0, UR-08): the counting took almost 3 s on a large project
                // without a sign; the busy cursor shows that it runs
                QApplication::setOverrideCursor(Qt::WaitCursor);
                QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
                StatisticsDialog d(m_project.get(), this);
                QApplication::restoreOverrideCursor();
                d.exec();
            }));
    connect(act(QStringLiteral("history"), tr("&Writing History"), QStringLiteral("view-calendar")), &QAction::triggered,
            this, withProject([this] {
                HistoryDialog d(m_project.get(), this);
                d.exec();
            }));
    connect(act(QStringLiteral("revisionPass"), tr("Revision P&ass"), QStringLiteral("qb-revision")), &QAction::triggered, this,
            withProject([this] { openRevisionPass(); }));
    connect(act(QStringLiteral("revisionList"), tr("Revision To-Do List"), QStringLiteral("qb-revision-list")), &QAction::triggered, this,
            withProject([this] { showRevisionList(); }));
    connect(act(QStringLiteral("emptyTrash"), tr("&Empty Trash…"), QStringLiteral("trash-empty")), &QAction::triggered, this,
            withProject([this] {
                if (m_project->trash()->children.isEmpty())
                    return;
                // 0.81.0 (audit of 0.80.0, F-08): the question names the snapshots that go with the documents
                const QList<BinderItem *> inTrash = m_project->trash()->descendants();
                int snaps = 0;
                for (BinderItem *it : inTrash)
                    if (it->hasSnapshots)
                        snaps += int(snapshots::list(m_project.get(), it->id).size());
                QString question = tr("Delete %Ln document(s) in the Trash forever?", "", int(inTrash.size()));
                if (snaps > 0)
                    question += QLatin1Char(' ') + tr("Their %Ln snapshot(s) (goes|go) with them.", "", snaps);
                question += QLatin1Char(' ') + tr("This cannot be undone.");
                if (ask::question(this, tr("Empty Trash"), question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No, tr("Empty Trash"))
                    != QMessageBox::Yes)
                    return;
                for (EditorPane *p : m_panes)
                    p->showItems({}, false);
                QString err;
                if (!m_project->model()->emptyTrash(&err))
                    noteSaveFailed(err); // the files stay until a save works (the project file still lists them)
            }));
    // Project > Delete Old Snapshots (0.61.1)
    connect(act(QStringLiteral("deleteSnapshots"), tr("&Delete Old Snapshots…"), QStringLiteral("edit-clear")), &QAction::triggered,
            this, withProject([this] { deleteOldSnapshots(true); }));
    // Project > Check and Clean Up (0.114.0)
    connect(act(QStringLiteral("checkProject"), tr("&Check and Clean Up…"), QStringLiteral("edit-find")), &QAction::triggered, this,
            withProject([this] { checkProject(); }));
    // Project > Series (0.116.0): the characters, places and things that the books of a series share
    connect(act(QStringLiteral("series"), tr("Ser&ies..."), QStringLiteral("qb-book-blue")), &QAction::triggered, this, withProject([this] { showSeries(); }));
    connect(act(QStringLiteral("showProjectFolder"), tr("Show Project in &File Manager"), QStringLiteral("folder-open")),
            &QAction::triggered, this, withProject([this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_project->displayFolder())); }));

    // ---- documents
    connect(act(QStringLiteral("openOther"), tr("Open in &Other Editor"), QStringLiteral("view-split-left-right")),
            &QAction::triggered, this, [this] {
                const auto items = actionItems();
                if (items.isEmpty())
                    return;
                EditorPane *o = ensureOtherPane();
                o->showItems(items);
            });
    connect(act(QStringLiteral("quickRef"), tr("Open as &Quick Reference"), QStringLiteral("window-new")), &QAction::triggered,
            this, [this] {
                for (BinderItem *it : actionItems())
                    openQuickReference(it);
            });
    connect(act(QStringLiteral("openCopyholder"), tr("Open in &Copyholder"), QStringLiteral("view-right-new")),
            &QAction::triggered, this, [this] {
                const auto items = actionItems();
                if (!items.isEmpty() && m_active)
                    m_active->openCopyholder(items.first());
            });
    connect(act(QStringLiteral("closeCopyholder"), tr("Close Copy&holder"), QStringLiteral("view-right-close")),
            &QAction::triggered, this, [this] {
                if (m_active)
                    m_active->closeCopyholder();
            });
    connect(act(QStringLiteral("rename"), tr("&Rename"), QStringLiteral("edit-rename"), QKeySequence(Qt::Key_F2)),
            &QAction::triggered, this, [this] {
                const auto items = actionItems();
                if (items.size() != 1)
                    return;
                if (m_active->mode() == ViewMode::Corkboard && m_active->corkboard()->hasFocus())
                    m_active->corkboard()->editTitleOf(items.first());
                else
                    m_binder->editTitle(items.first());
            });
    connect(act(QStringLiteral("duplicate"), tr("&Duplicate"), QStringLiteral("edit-copy"), QKeySequence(Qt::CTRL | Qt::Key_D)),
            &QAction::triggered, this, [this] { duplicateItems(); });
    connect(act(QStringLiteral("trash"), tr("Move to &Trash"), QStringLiteral("edit-delete")), &QAction::triggered, this,
            withProject([this] {
                QList<BinderItem *> items;
                for (BinderItem *it : actionItems())
                    if (!it->isRootFolder())
                        items << it;
                if (items.isEmpty())
                    return;
                if (m_project->isInTrash(items.first())) {
                    QMessageBox::information(this, tr("Trash"), tr("Use Project ▸ Empty Trash to delete documents for ever."));
                    return;
                }
                m_project->model()->moveToTrash(items);
                for (EditorPane *p : m_panes)
                    p->refresh(items);
            }));
    connect(act(QStringLiteral("split"), tr("&Split at Selection"), QString(), QKeySequence(Qt::CTRL | Qt::Key_K)),
            &QAction::triggered, this, [this] { splitDocument(false); });
    connect(act(QStringLiteral("splitTitle"), tr("Split with Selection as &Title"), QString(),
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K)),
            &QAction::triggered, this, [this] { splitDocument(true); });
    connect(act(QStringLiteral("merge"), tr("&Merge Documents"), QString(), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M)),
            &QAction::triggered, this, [this] { mergeDocuments(); });
    connect(act(QStringLiteral("toFolder"), tr("Convert to &Folder"), QStringLiteral("folder")), &QAction::triggered, this,
            withProject([this] {
                for (BinderItem *it : actionItems())
                    if (it->type == ItemType::Text)
                        m_project->model()->setItemType(it, ItemType::Folder);
                updateActions();
            }));
    // 0.94.0 (item 76): the selected items into a new folder at the place of the first one (one undo step)
    connect(act(QStringLiteral("group"), tr("&Group"), QStringLiteral("folder-new"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_J)),
            &QAction::triggered, this, withProject([this] { groupItems(actionItems()); }));
    a[QStringLiteral("group")]->setToolTip(tr("Put the selected documents into a new folder, at the place of the first one"));
    // 0.94.0 (item 67): a sheet document (a character or place sheet) becomes an Object; the binder item then shows it
    connect(act(QStringLiteral("sheetToObject"), tr("Convert &Sheet to Object"), QStringLiteral("user-identity")), &QAction::triggered, this,
            withProject([this] { sheetsToObjects(actionItems()); }));
    a[QStringLiteral("sheetToObject")]->setToolTip(
        tr("Make an Object (Window > Objects) of the selected sheet documents: the title is the name, the text goes into Other, a picture becomes the picture. The binder item then shows the Object; the document keeps its text."));
    connect(act(QStringLiteral("toText"), tr("Convert to Te&xt Document"), QStringLiteral("text-x-generic")),
            &QAction::triggered, this, withProject([this] {
                for (BinderItem *it : actionItems())
                    if (it->type == ItemType::Folder)
                        m_project->model()->setItemType(it, ItemType::Text);
                updateActions();
            }));
    QAction *inc = act(QStringLiteral("includeCompile"), tr("&Include in Compile"));
    inc->setCheckable(true);
    connect(inc, &QAction::triggered, this, withProject([this] {
        const bool on = a[QStringLiteral("includeCompile")]->isChecked();
        for (BinderItem *it : actionItems()) {
            it->includeInCompile = on;
            m_project->notifyItemChanged(it, false);
        }
    }));
    connect(act(QStringLiteral("snapshot"), tr("Take &Snapshot"), QStringLiteral("camera-photo"), QKeySequence(Qt::CTRL | Qt::Key_5)),
            &QAction::triggered, this, withProject([this] {
                int n = 0;
                QStringList failed;
                QString firstError, titleError;
                for (BinderItem *it : actionItems()) {
                    if (!it->hasText())
                        continue;
                    QString err;
                    if (snapshots::take(m_project.get(), it->id, tr("Snapshot"), &err)) {
                        ++n;
                        if (!err.isEmpty() && titleError.isEmpty()) // 0.81.0: taken, but its title not stored
                            titleError = err;
                    } else {
                        failed << it->title;
                        if (firstError.isEmpty())
                            firstError = err;
                    }
                }
                m_inspector->refreshAll();
                notifySnapshots(n);
                // 0.64.2: a snapshot that could not be written is reported (it failed silently)
                if (!failed.isEmpty())
                    QMessageBox::warning(this, tr("Snapshot"),
                                         tr("The snapshot of %n document(s) could not be saved: %1\n%2", nullptr, int(failed.size()))
                                             .arg(failed.mid(0, 5).join(QLatin1String(", ")), firstError));
                else if (!titleError.isEmpty())
                    QMessageBox::warning(this, tr("Snapshot"), titleError);
                QApplication::beep();
                if (n)
                    setWindowTitle(windowTitle()); // no status bar: inspector shows the new snapshot
            }));
    connect(act(QStringLiteral("snapshotTitle"), tr("Take Snapshot With &Title…"), QStringLiteral("camera-photo"),
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_5)),
            &QAction::triggered, this, withProject([this] {
                m_inspector->showTab(Inspector::Snapshots);
                m_inspector->takeSnapshot(true);
            }));
    connect(act(QStringLiteral("showSnapshots"), tr("Show Snapshots")), &QAction::triggered, this, [this] {
        m_inspector->show();
        a[QStringLiteral("showInspector")]->setChecked(true);
        m_inspector->showTab(Inspector::Snapshots);
    });
    connect(act(QStringLiteral("bookmark"), tr("Add to Project &Bookmarks"), QStringLiteral("bookmark-new")),
            &QAction::triggered, this, withProject([this] {
                addToProjectBookmarks(actionItems());
            }));
    connect(act(QStringLiteral("reveal"), tr("&Reveal in Binder"), QStringLiteral("go-jump"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R)),
            &QAction::triggered, this, [this] {
                if (BinderItem *it = m_active->currentItem()) {
                    m_binder->show();
                    m_updatingUi = true;
                    m_binder->reveal(it);
                    m_updatingUi = false;
                    m_binder->flash(it); // blinks twice, so it is found at once (0.60.3)
                }
            });
    QAction *lock = act(QStringLiteral("lock"), tr("&Lock in Place"), QStringLiteral("object-locked"));
    lock->setCheckable(true);
    connect(lock, &QAction::triggered, this, [this](bool on) { m_active->setLocked(on); });

    // ---- format
    auto fmt = [&](const QString &key, const QString &text, const QString &icon, const QKeySequence &ks,
                   std::function<void(TextEditor *)> fn, bool checkable = false) {
        QAction *ac = act(key, text, icon, ks);
        ac->setCheckable(checkable);
        connect(ac, &QAction::triggered, this, [this, fn, key] {
            // the notes of a mind map (0.99.0): what a note can hold; the color asks first
            if (NoteFormatTarget *nt = noteTargetNow()) {
                if (nt->noteFormatEnabled(key)) {
                    QVariant v;
                    bool go = true;
                    if (key == QLatin1String("textColor")) {
                        const QColor now = nt->noteFormatState().textColor;
                        const QColor c = QColorDialog::getColor(now.isValid() ? now : Qt::black, this);
                        go = c.isValid();
                        v = c;
                    }
                    if (go)
                        nt->noteFormatApply(key, v);
                }
                updateFormatBar();
                return;
            }
            // the text of an object (0.21.1): only the commands it can hold
            if (ObjectTextEdit *o = objectTextTarget()) {
                objectFormat(key, o);
                updateFormatBar();
                return;
            }
            // the keyboard elsewhere in the Objects window: no text to format there
            if (QWidget *f = QApplication::focusWidget(); f && qobject_cast<ObjectsWindow *>(f->window()))
                return;
            if (TextEditor *e = editor()) {
                // 0.90.1 (UR-12): one command, one undo step (Bold made two: Undo had to be pressed twice)
                QTextCursor block(e->document());
                block.beginEditBlock();
                fn(e);
                block.endEditBlock();
                updateFormatBar();
            }
        });
        return ac;
    };
    fmt(QStringLiteral("bold"), tr("Bo&ld"), QStringLiteral("format-text-bold"), QKeySequence::Bold, [](TextEditor *e) { e->toggleBold(); }, true);
    fmt(QStringLiteral("italic"), tr("&Italic"), QStringLiteral("format-text-italic"), QKeySequence::Italic,
        [](TextEditor *e) { e->toggleItalic(); }, true);
    fmt(QStringLiteral("underline"), tr("&Underline"), QStringLiteral("format-text-underline"), QKeySequence::Underline,
        [](TextEditor *e) { e->toggleUnderline(); }, true);
    fmt(QStringLiteral("strike"), tr("&Strikethrough"), QStringLiteral("format-text-strikethrough"), QKeySequence(),
        [](TextEditor *e) { e->toggleStrike(); }, true);
    fmt(QStringLiteral("superscript"), tr("Su&perscript"), QStringLiteral("format-text-superscript"),
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Plus), [](TextEditor *e) { e->toggleSuperscript(); }, true);
    fmt(QStringLiteral("subscript"), tr("Su&bscript"), QStringLiteral("format-text-subscript"),
        QKeySequence(Qt::CTRL | Qt::Key_Equal), [](TextEditor *e) { e->toggleSubscript(); }, true);
    fmt(QStringLiteral("highlight"), tr("&Highlight"), QStringLiteral("draw-highlight"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H),
        [](TextEditor *e) { e->toggleHighlight(); });
    fmt(QStringLiteral("alignLeft"), tr("Align &Left"), QStringLiteral("format-justify-left"), QKeySequence(Qt::CTRL | Qt::Key_BraceLeft),
        [](TextEditor *e) { e->setAlignment(Qt::AlignLeft); }, true);
    fmt(QStringLiteral("alignCenter"), tr("&Center"), QStringLiteral("format-justify-center"), QKeySequence(Qt::CTRL | Qt::Key_Bar),
        [](TextEditor *e) { e->setAlignment(Qt::AlignHCenter); }, true);
    fmt(QStringLiteral("alignRight"), tr("Align &Right"), QStringLiteral("format-justify-right"),
        QKeySequence(Qt::CTRL | Qt::Key_BraceRight), [](TextEditor *e) { e->setAlignment(Qt::AlignRight); }, true);
    fmt(QStringLiteral("alignJustify"), tr("&Justify"), QStringLiteral("format-justify-fill"), QKeySequence(),
        [](TextEditor *e) { e->setAlignment(Qt::AlignJustify); }, true);
    fmt(QStringLiteral("bullets"), tr("&Bulleted List"), QStringLiteral("format-list-unordered"), QKeySequence(),
        [](TextEditor *e) { e->toggleList(false); });
    fmt(QStringLiteral("numbers"), tr("&Numbered List"), QStringLiteral("format-list-ordered"), QKeySequence(),
        [](TextEditor *e) { e->toggleList(true); });
    fmt(QStringLiteral("indent"), tr("&Indent List Item"), QStringLiteral("format-indent-more"), QKeySequence(),
        [](TextEditor *e) { e->indentList(1); });
    fmt(QStringLiteral("outdent"), tr("&Outdent List Item"), QStringLiteral("format-indent-less"), QKeySequence(),
        [](TextEditor *e) { e->indentList(-1); });
    fmt(QStringLiteral("clearFormat"), tr("&Clear Formatting"), QStringLiteral("edit-clear"), QKeySequence(),
        [](TextEditor *e) { e->clearFormatting(); });
    fmt(QStringLiteral("textColor"), tr("Text &Color…"), QStringLiteral("format-text-color"), QKeySequence(), [this](TextEditor *e) {
        const QColor now = e->charSpecAtCursor().color;
        const QColor c = QColorDialog::getColor(now.isValid() ? now : e->palette().color(QPalette::Text), this);
        if (c.isValid())
            e->setTextColor(c);
    });
    fmt(QStringLiteral("textColorAuto"), tr("&Automatic Text Color"), QString(), QKeySequence(),
        [](TextEditor *e) { e->setTextColor(QColor()); });
    fmt(QStringLiteral("showFonts"), tr("Show &Fonts…"), QStringLiteral("font"), QKeySequence(Qt::CTRL | Qt::Key_T),
        [this](TextEditor *e) { showFontDialog(e); });
    fmt(QStringLiteral("fontBigger"), tr("Bi&gger"), QStringLiteral("format-font-size-more"), QKeySequence(QStringLiteral("Ctrl+>")),
        [](TextEditor *e) { e->changeFontSize(1); });
    fmt(QStringLiteral("fontSmaller"), tr("S&maller"), QStringLiteral("format-font-size-less"), QKeySequence(QStringLiteral("Ctrl+<")),
        [](TextEditor *e) { e->changeFontSize(-1); });
    fmt(QStringLiteral("paragraph"), tr("&Paragraph…"), QString(), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_P),
        [this](TextEditor *e) { showParagraphDialog(e); });
    fmt(QStringLiteral("indentMore"), tr("&Increase Indent"), QStringLiteral("format-indent-more"), QKeySequence(),
        [](TextEditor *e) { e->changeLeftIndent(units::toPx(units::metric() ? 1.0 : 0.5)); });
    fmt(QStringLiteral("indentLess"), tr("&Decrease Indent"), QStringLiteral("format-indent-less"), QKeySequence(),
        [](TextEditor *e) { e->changeLeftIndent(-units::toPx(units::metric() ? 1.0 : 0.5)); });
    fmt(QStringLiteral("resetParagraph"), tr("Reset Paragraph &Formatting"), QString(), QKeySequence(),
        [](TextEditor *e) { e->resetParagraphFormatting(); });
    connect(act(QStringLiteral("styleNew"), tr("&New Style From Selection…")), &QAction::triggered, this,
            withProject([this] { newStyleFromSelection(); }));
    connect(act(QStringLiteral("styleRedefine"), tr("&Redefine Style From Selection…")), &QAction::triggered, this,
            withProject([this] { redefineStyleFromSelection(); }));
    connect(act(QStringLiteral("stylesPanel"), tr("Styles &Panel")), &QAction::triggered, this, [this] { showStylesPanel(); });
    connect(act(QStringLiteral("styleImport"), tr("&Import Styles…")), &QAction::triggered, this,
            withProject([this] { importStyles(); }));
    connect(act(QStringLiteral("styleSaveDefault"), tr("&Use These Styles in New Projects")), &QAction::triggered, this,
            withProject([this] { saveStylesAsDefault(); }));
    fmt(QStringLiteral("copyFormat"), tr("Cop&y Formatting"), QString(), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C),
        [](TextEditor *e) { e->copyFormatting(); });
    fmt(QStringLiteral("pasteFormat"), tr("Apply Copied Formattin&g"), QString(), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_V),
        [](TextEditor *e) { e->pasteFormatting(); });
    for (double sp : {1.0, 1.09, 1.15, 1.2, 1.5, 2.0}) // 0.99.0: 1.09 as in the format bar's list
        fmt(QStringLiteral("line%1").arg(qRound(sp * 100)), QLocale().toString(sp, 'f', qRound(sp * 100) % 10 ? 2 : 1), QString(),
            QKeySequence(), [sp](TextEditor *e) { e->setLineSpacing(sp); });
    {
        QAction *r = act(QStringLiteral("showRuler"), tr("Show &Ruler"), QString(), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_R));
        r->setCheckable(true);
        r->setChecked(AppSettings::instance().showRuler);
        connect(r, &QAction::toggled, this, [](bool on) {
            if (AppSettings::instance().showRuler == on)
                return;
            AppSettings::instance().showRuler = on;
            AppSettings::instance().notifyChanged();
        });
    }
    {
        // 0.60.1: spaces, tabs and paragraph ends drawn in the text (also a button of the toolbar)
        QAction *inv = act(QStringLiteral("showInvisibles"), tr("Show &Invisibles"), QString::fromLatin1(icons::kShowInvisibles));
        inv->setCheckable(true);
        inv->setChecked(AppSettings::instance().showInvisibles);
        inv->setToolTip(tr("Show spaces, tabs, line breaks and paragraph ends in the text (not printed)"));
        TextEditor::setShowInvisibles(AppSettings::instance().showInvisibles);
        connect(inv, &QAction::toggled, this, [](bool on) {
            TextEditor::setShowInvisibles(on);
            if (AppSettings::instance().showInvisibles == on)
                return;
            AppSettings::instance().showInvisibles = on;
            AppSettings::instance().notifyChanged();
        });
    }
    createScriptActions();
    createMediaActions();
    connect(act(QStringLiteral("defaultFormatting"), tr("Text to &Default Formatting…")), &QAction::triggered, this,
            withProject([this] { convertToDefaultFormatting(); }));
    m_revisionGroup = new QActionGroup(this);
    for (int lvl = 0; lvl <= 5; ++lvl) {
        QAction *r = act(QStringLiteral("rev%1").arg(lvl), lvl == 0 ? tr("Off") : tr("Revision %1").arg(lvl));
        r->setCheckable(true);
        r->setChecked(lvl == 0);
        if (lvl > 0) {
            QPixmap pm(12, 12);
            pm.fill(text::revisionColor(lvl));
            r->setIcon(QIcon(pm));
        }
        m_revisionGroup->addAction(r);
        connect(r, &QAction::triggered, this, [lvl] { TextEditor::setRevisionLevel(lvl); });
    }

    // ---- insert
    fmt(QStringLiteral("comment"), tr("&Comment"), QStringLiteral("edit-comment"), QKeySequence(Qt::SHIFT | Qt::Key_F2),
        [this](TextEditor *) {
            m_inspector->show();
            a[QStringLiteral("showInspector")]->setChecked(true);
            m_inspector->addLinkedNote(false);
        });
    fmt(QStringLiteral("footnote"), tr("&Footnote"), QStringLiteral("insert-text-frame"),
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F2), [this](TextEditor *) {
            m_inspector->show();
            a[QStringLiteral("showInspector")]->setChecked(true);
            m_inspector->addLinkedNote(true);
        });
    fmt(QStringLiteral("annotation"), tr("Inline &Annotation"), QStringLiteral("view-pim-notes"),
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A), [](TextEditor *e) { e->addInlineNote(NoteKind::InlineAnnotation); });
    fmt(QStringLiteral("inlineFootnote"), tr("&Inline Footnote"), QStringLiteral("format-text-superscript"),
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_F), [](TextEditor *e) { e->addInlineNote(NoteKind::InlineFootnote); });
    fmt(QStringLiteral("image"), tr("&Picture From File…"), QStringLiteral("insert-image"), QKeySequence(), [this](TextEditor *e) {
        const QString f = QFileDialog::getOpenFileName(this, tr("Insert Picture"), QDir::homePath(),
                                                       tr("Images (*.png *.jpg *.jpeg *.gif *.bmp *.webp)"));
        if (!f.isEmpty())
            e->insertImageFile(f);
    });
    // tables and pictures (0.62)
    fmt(QStringLiteral("insertTable"), tr("&Table…"), QStringLiteral("insert-table"), QKeySequence(),
        [](TextEditor *e) { e->editInsertTable(); });
    fmt(QStringLiteral("tableRowAbove"), tr("Insert Row &Above"), QString(), QKeySequence(), [](TextEditor *e) { e->tableInsertRows(false); });
    fmt(QStringLiteral("tableRowBelow"), tr("Insert Row &Below"), QString(), QKeySequence(), [](TextEditor *e) { e->tableInsertRows(true); });
    fmt(QStringLiteral("tableColLeft"), tr("Insert Column &Left"), QString(), QKeySequence(), [](TextEditor *e) { e->tableInsertColumns(false); });
    fmt(QStringLiteral("tableColRight"), tr("Insert Column &Right"), QString(), QKeySequence(), [](TextEditor *e) { e->tableInsertColumns(true); });
    fmt(QStringLiteral("tableDeleteRows"), tr("Delete R&ows"), QString(), QKeySequence(), [](TextEditor *e) { e->tableRemoveRows(); });
    fmt(QStringLiteral("tableDeleteCols"), tr("D&elete Columns"), QString(), QKeySequence(), [](TextEditor *e) { e->tableRemoveColumns(); });
    fmt(QStringLiteral("tableDelete"), tr("Delete &Table"), QString(), QKeySequence(), [](TextEditor *e) { e->tableRemove(); });
    fmt(QStringLiteral("tableMerge"), tr("&Merge Cells"), QString(), QKeySequence(), [](TextEditor *e) { e->tableMergeCells(); });
    fmt(QStringLiteral("tableSplit"), tr("&Split Cell"), QString(), QKeySequence(), [](TextEditor *e) { e->tableSplitCell(); });
    fmt(QStringLiteral("tableCellColor"), tr("Cell &Color…"), QString(), QKeySequence(), [this](TextEditor *e) {
        const QColor c = QColorDialog::getColor(Qt::white, this, tr("Cell Color"));
        if (c.isValid())
            e->tableSetCellColor(c);
    });
    fmt(QStringLiteral("tableCellColorClear"), tr("Cell Color of the &Design"), QString(), QKeySequence(),
        [](TextEditor *e) { e->tableSetCellColor(QColor()); });
    fmt(QStringLiteral("tableProperties"), tr("Table &Properties…"), QString(), QKeySequence(), [](TextEditor *e) { e->editTableProperties(); });
    fmt(QStringLiteral("picture"), tr("P&icture…"), QStringLiteral("insert-image"), QKeySequence(),
        [](TextEditor *e) { e->editPicture(e->pictureAtCursor()); });
    fmt(QStringLiteral("insertDate"), tr("Current &Date"), QStringLiteral("view-calendar"), QKeySequence(), [](TextEditor *e) {
        // File > Options > Editing > "Insert the date using a custom format" (0.21)
        const QString f = AppSettings::instance().customDateFormat;
        e->insertPlainText(f.isEmpty() ? QDate::currentDate().toString(Qt::ISODate) : QDateTime::currentDateTime().toString(f));
    });
    // Format > Bibliography/Citations (0.21): starts the program chosen in File > Options > General > Citations
    connect(act(QStringLiteral("citations"), tr("&Bibliography/Citations…")), &QAction::triggered, this, [this] {
        QStringList args = QProcess::splitCommand(AppSettings::instance().citationsApp.trimmed());
        if (args.isEmpty())
            return;
        const QString program = args.takeFirst();
        if (!QProcess::startDetached(program, args))
            QMessageBox::warning(this, tr("Bibliography/Citations"),
                                 tr("\"%1\" could not be started. Check the program under File > Options > General > Citations.").arg(program));
    });
    fmt(QStringLiteral("insertTime"), tr("C&urrent Time"), QStringLiteral("chronometer"), QKeySequence(),
        [](TextEditor *e) { e->insertPlainText(QTime::currentTime().toString(QStringLiteral("HH:mm"))); });

    // ---- navigate
    connect(act(QStringLiteral("back"), tr("&Back"), QStringLiteral("go-previous"), QKeySequence(Qt::CTRL | Qt::Key_BracketLeft)),
            &QAction::triggered, this, [this] { m_active->goBack(); });
    connect(act(QStringLiteral("forward"), tr("&Forward"), QStringLiteral("go-next"), QKeySequence(Qt::CTRL | Qt::Key_BracketRight)),
            &QAction::triggered, this, [this] { m_active->goForward(); });
    auto sibling = [this](bool next) {
        if (!m_project)
            return;
        BinderItem *cur = m_active->currentItem();
        if (!cur)
            return;
        QList<BinderItem *> order;
        for (BinderItem *it : m_project->allItems())
            if (!it->isRootFolder())
                order << it;
        int i = int(order.indexOf(cur));
        i += next ? 1 : -1;
        if (i < 0 || i >= order.size())
            return;
        loadInPane(m_active, {order[i]});
        m_updatingUi = true;
        m_binder->select({order[i]}, false);
        m_updatingUi = false;
    };
    connect(act(QStringLiteral("prevDoc"), tr("&Previous Document"), QStringLiteral("go-up"), QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Up)),
            &QAction::triggered, this, [sibling] { sibling(false); });
    connect(act(QStringLiteral("nextDoc"), tr("Next &Document"), QStringLiteral("go-down"), QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Down)),
            &QAction::triggered, this, [sibling] { sibling(true); });
    connect(act(QStringLiteral("enclosingGroup"), tr("En&closing Group"), QStringLiteral("go-parent-folder")),
            &QAction::triggered, this, [this] {
                m_active->goToEnclosingGroup();
                refreshInspector();
                updateActions();
            });
    a[QStringLiteral("enclosingGroup")]->setToolTip(tr("Show the folder or group the document in the editor belongs to"));
    connect(act(QStringLiteral("focusBinder"), tr("Focus Bi&nder"), QString(), QKeySequence(Qt::ALT | Qt::Key_1)),
            &QAction::triggered, this, [this] {
                m_binder->show();
                m_binder->tree()->setFocus();
            });
    connect(act(QStringLiteral("focusEditor"), tr("Focus &Editor"), QString(), QKeySequence(Qt::ALT | Qt::Key_2)),
            &QAction::triggered, this, [this] { m_active->focusEditor(); });
    connect(act(QStringLiteral("switchEditor"), tr("&Switch Editor"), QString(), QKeySequence(Qt::Key_F6)), &QAction::triggered,
            this, [this] {
                if (EditorPane *o = otherPane(m_active); o && o->isVisible()) {
                    setActivePane(o);
                    o->focusEditor();
                }
            });

    // ---- help
    connect(act(QStringLiteral("manual"), tr("&User Manual"), QStringLiteral("help-contents"), QKeySequence::HelpContents),
            &QAction::triggered, this, [this] {
                // (from a dialog: the manual's window is a child of that dialog, so that its modality does not block it)
                QWidget *aw = QApplication::activeWindow();
                QWidget *parent = aw && aw != this && aw->window() != this && !qobject_cast<ManualWindow *>(aw) ? aw : this;
                showManual(parent, manualSection());
            });
    manualhelp::installF1(a[QStringLiteral("manual")], this); // (F1 in a dialog: the section of that dialog)
    connect(act(QStringLiteral("quickStart"), tr("&Quick Start Guide")), &QAction::triggered, this,
            [this] { showQuickStartGuide(this); });
    a[QStringLiteral("quickStart")]->setToolTip(tr("Where the important settings are, and what %1 can do")
                                                    .arg(QLatin1String(QB_APP_NAME)));
    connect(act(QStringLiteral("welcome"), tr("&Welcome Project…"), QStringLiteral("help-hint")), &QAction::triggered, this,
            [this] { openWelcomeProject(); });
    a[QStringLiteral("welcome")]->setToolTip(tr("A short project that shows what %1 has beyond the usual: icon bar, zoom per "
                                                "part, mind maps, objects and more")
                                                 .arg(QLatin1String(QB_APP_NAME)));
    connect(act(QStringLiteral("licenses"), tr("Third-Party &Licenses")), &QAction::triggered, this,
            [this] { showThirdPartyLicenses(this); });
    connect(act(QStringLiteral("placeholders"), tr("List of All Place&holders")), &QAction::triggered, this,
            [this] { showPlaceholders(); });
    connect(act(QStringLiteral("pluginFolder"), tr("Open &Plugin Folder")), &QAction::triggered, this, [] {
        const QString d = dataDir() + QLatin1String("/plugins");
        QDir().mkpath(d);
        QDesktopServices::openUrl(QUrl::fromLocalFile(d));
    });
    QAction *integrate = act(QStringLiteral("integrate"), tr("Add to &Application Menu…"));
    connect(integrate, &QAction::triggered, this, [this] {
        if (appmenu::hasEntry()) {
            removeFromApplicationMenu();
        } else if (appmenu::canMove()) {
            askApplicationMenu(tr("Add to Application Menu"),
                               tr("Add %1 to the application menu, so that you can start it like any other program and open "
                                  "projects by double-clicking them?")
                                   .arg(QLatin1String(QB_APP_NAME)),
                               false);
        } else {
            addToApplicationMenu(false, false);
        }
    });
    // Linux desktop files mean nothing on Windows; the installer registers the program there (port, W4)
    integrate->setVisible(false);
    integrate->setEnabled(false);
    // W4b: the portable program's guide again (where it keeps its files, backups, notes, Start menu, file types)
    QAction *thisComputer = act(QStringLiteral("thisComputer"), tr("&This Computer…"), QStringLiteral("computer"));
    thisComputer->setToolTip(tr("Where the program keeps its files, the backup folder, the place of notes and transcriptions, "
                                "the Start menu entry and the project file types"));
    connect(thisComputer, &QAction::triggered, this, [this] {
        FirstStartDialog dlg(this, true);
        if (dlg.exec() == QDialog::Accepted)
            dlg.take();
        updateBackupState();
    });
    thisComputer->setVisible(portable::active());
    thisComputer->setEnabled(portable::active());
    connect(act(QStringLiteral("addonManager"), tr("Add-on &Manager…"), QStringLiteral("preferences-plugin")),
            &QAction::triggered, this, &MainWindow::showAddonManager);
    connect(act(QStringLiteral("about"), tr("A&bout %1").arg(QLatin1String(QB_APP_NAME)), QStringLiteral("help-about")),
            &QAction::triggered, this, [this] { showAbout(); });
    // 0.104.0 (item 235): removes the program and everything it put on this computer; the projects and the backups stay
    connect(act(QStringLiteral("uninstall"), tr("U&ninstall…"), QStringLiteral("edit-delete")),
            &QAction::triggered, this, [this] { uninstallProgram(); });
    a[QStringLiteral("uninstall")]->setToolTip(tr("Removes the program, its settings, add-ons and models; your projects and backups stay"));
    connect(act(QStringLiteral("systemInfo"), tr("&System Information"), QStringLiteral("dialog-information")),
            &QAction::triggered, this, [this] {
                SystemInfoDialog dlg(m_project.get(), this);
                dlg.exec();
            });
    a[QStringLiteral("systemInfo")]->setToolTip(tr("Program, versions and computer at a glance, to copy into a problem report"));
    // 0.93.0: where to report a problem: the repository's issue forms (a security problem goes privately: SECURITY.md)
    connect(act(QStringLiteral("reportProblem"), tr("Report a Problem"), QStringLiteral("help-hint")),
            &QAction::triggered, this, [] {
                QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/Shelin-boop/Quillbinder_Collection/issues/new/choose")));
            });
    a[QStringLiteral("reportProblem")]->setToolTip(tr("Opens the project's page for reports of problems and wishes in your browser"));
    connect(act(QStringLiteral("crashReports"), tr("&Crash Reports…")), &QAction::triggered, this, [this] {
        CrashReportsDialog dlg(this);
        dlg.exec();
    });
    connect(act(QStringLiteral("keyboardShortcuts"), tr("&Keyboard Shortcuts…"), QStringLiteral("configure-shortcuts")),
            &QAction::triggered, this, [this] { OptionsDialog::run(this, {}, OptionsDialog::Keyboard); });

    // ---- edit: select
    fmt(QStringLiteral("selectAnnotation"), tr("Select Annotation &or Note"), QString(), QKeySequence(), [](TextEditor *e) {
        const QString id = e->noteIdAt(e->textCursor().position());
        if (!id.isEmpty())
            e->selectNote(id);
    });

    // ---- view: bars, corkboard and outliner options
    {
        QAction *tb = act(QStringLiteral("showToolbar"), tr("Show &Toolbar"));
        tb->setCheckable(true);
        tb->setChecked(true);
        connect(act(QStringLiteral("customizeToolbars"), tr("&Customize Toolbars…"), QStringLiteral("configure-toolbars")),
                &QAction::triggered, this, [this] { customizeToolbars(0); });
        // 0.91.0: a switch for each of the seven toolbars, and the way back to their standard places
        for (toolbars::Bar b : toolbars::allBars()) {
            QAction *one = act(toolbars::barCommand(b), toolbars::barName(b));
            one->setCheckable(true);
            const QString key = toolbars::barKey(b);
            one->setChecked(!AppSettings::instance().toolbarHidden.contains(key));
            connect(one, &QAction::toggled, this, [this, key](bool on) {
                if (m_applyingBars)
                    return;
                AppSettings &s = AppSettings::instance();
                if (on)
                    s.toolbarHidden.removeAll(key);
                else if (!s.toolbarHidden.contains(key))
                    s.toolbarHidden << key;
                s.save();
                applyBarVisibility();
            });
        }
        connect(act(QStringLiteral("resetToolbarPlaces"), tr("Reset Toolbar &Places")), &QAction::triggered, this,
                [this] { resetToolbarPlaces(); });
        // 0.99.0: Toolbar Size: one size for every bar (a group of three choices)
        m_toolbarSizeMenu = new QMenu(tr("Toolbar &Size"), this);
        m_toolbarSizeMenu->setObjectName(QStringLiteral("toolbarSizeMenu"));
        m_toolbarSizeGroup = new QActionGroup(this);
        m_toolbarSizeGroup->setExclusive(true);
        for (int side : {toolbars::kSmall, toolbars::kNormal, toolbars::kLarge}) {
            const QString name = side == toolbars::kSmall ? tr("&Small") : side == toolbars::kNormal ? tr("&Normal") : tr("&Large");
            QAction *one = act(side == toolbars::kSmall ? QStringLiteral("toolbarSizeSmall")
                                 : side == toolbars::kNormal ? QStringLiteral("toolbarSizeNormal") : QStringLiteral("toolbarSizeLarge"), name);
            one->setCheckable(true);
            one->setData(side);
            one->setActionGroup(m_toolbarSizeGroup);
            m_toolbarSizeMenu->addAction(one);
            connect(one, &QAction::triggered, this, [this, side] { setToolbarSize(side); });
        }
        {
            const int now = toolbars::nearestSize(AppSettings::instance().toolbarIconSize);
            for (QAction *one : m_toolbarSizeGroup->actions())
                one->setChecked(one->data().toInt() == now);
        }
        QAction *fs = act(QStringLiteral("fullScreen"), tr("&Full Screen"), QStringLiteral("view-fullscreen"),
                          QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F11));
        fs->setCheckable(true);
        connect(fs, &QAction::triggered, this, [this](bool on) {
            if (on) {
                m_maximizedBeforeFullScreen = isMaximized();
                showFullScreen();
            } else {
                leaveFullScreen();
            }
        });
        // 0.106.0 (item 258): in full screen the menu bar goes; this button at the bottom left opens all menus
        m_fullScreenButton = new QToolButton(this);
        m_fullScreenButton->setObjectName(QStringLiteral("fullScreenMenuButton"));
        m_fullScreenButton->setText(QStringLiteral("\u2630 ") + tr("Menus"));
        m_fullScreenButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
        m_fullScreenButton->setToolTip(tr("All menus while the window is in full screen; Escape leaves full screen"));
        m_fullScreenButton->setPopupMode(QToolButton::InstantPopup);
        m_fullScreenButton->setFocusPolicy(Qt::NoFocus);
        {
            auto *menu = new QMenu(m_fullScreenButton);
            menu->setObjectName(QStringLiteral("fullScreenMenu"));
            connect(menu, &QMenu::aboutToShow, this, [this, menu] {
                menu->clear();
                for (QAction *ac : menuBar()->actions())
                    if (ac->menu() && ac->isVisible())
                        menu->addAction(ac); // (the same menus as the menu bar's)
                menu->addSeparator();
                QAction *leave = menu->addAction(icons::action(QStringLiteral("view-fullscreen")), tr("&Leave Full Screen"), this,
                                                 [this] { leaveFullScreen(); });
                leave->setObjectName(QStringLiteral("leaveFullScreen"));
            });
            m_fullScreenButton->setMenu(menu);
        }
        m_fullScreenButton->hide();
        QAction *free = act(QStringLiteral("corkFreeform"), tr("&Freeform"), QStringLiteral("games-config-board"));
        free->setCheckable(true);
        connect(free, &QAction::triggered, this, [this](bool on) {
            m_active->chooseCorkMode(on ? int(Corkboard::Mode::Freeform) : int(Corkboard::Mode::Grid));
        });
        QAction *threads = act(QStringLiteral("corkLabels"), tr("Arrange by &Label"), QStringLiteral("view-time-schedule-baselined"));
        threads->setCheckable(true);
        connect(threads, &QAction::triggered, this, [this](bool on) {
            m_active->chooseCorkMode(on ? int(Corkboard::Mode::LabelThreads) : int(Corkboard::Mode::Grid));
        });
        connect(act(QStringLiteral("corkCommit"), tr("&Commit Freeform Order")), &QAction::triggered, this,
                [this] { m_active->corkboard()->commitFreeformOrder(); });
        QAction *lb = act(QStringLiteral("labelBinder"), tr("Label Color in &Binder"));
        lb->setCheckable(true);
        connect(lb, &QAction::triggered, this, [](bool on) {
            AppSettings::instance().labelColorInBinder = on;
            AppSettings::instance().notifyChanged();
        });
        QAction *li = act(QStringLiteral("labelIcons"), tr("Label Color in &Icons"));
        li->setCheckable(true);
        connect(li, &QAction::triggered, this, [](bool on) {
            AppSettings::instance().labelColorInIcons = on;
            AppSettings::instance().notifyChanged();
        });
        QAction *syn = act(QStringLiteral("outlinerSynopsis"), tr("Show &Synopses"));
        syn->setCheckable(true);
        connect(syn, &QAction::triggered, this, [this](bool on) {
            m_active->setOutlinerSynopsis(on);
        });
        QAction *aff = act(QStringLiteral("selectionAffectsOther"), tr("Selection Affects &Other Editor"),
                           QStringLiteral("document-export"));
        aff->setCheckable(true);
        connect(aff, &QAction::triggered, this, [this](bool on) { m_active->setSelectionAffectsOther(on); });
        QAction *affHolder = act(QStringLiteral("selectionAffectsCopyholder"), tr("Selection Affects Copy&holder"),
                                 QStringLiteral("document-import"));
        affHolder->setCheckable(true);
        connect(affHolder, &QAction::triggered, this, [this](bool on) {
            m_active->setSelectionAffects(on ? EditorPane::AffectsCopyholder : EditorPane::AffectsNothing);
        });
    }

    // ---- navigate: open, binder selection, inspector tabs
    connect(act(QStringLiteral("openInEditor"), tr("Open in &Editor"), QStringLiteral("document-open")), &QAction::triggered, this,
            [this] {
                const auto items = actionItems();
                if (!items.isEmpty())
                    loadInPane(m_active, items);
            });
    m_affectsGroup = new QActionGroup(this);
    for (const auto &m : {qMakePair(QStringLiteral("current"), tr("&Current Editor")),
                          qMakePair(QStringLiteral("first"), tr("&Left or Top Editor")),
                          qMakePair(QStringLiteral("second"), tr("&Right or Bottom Editor")),
                          qMakePair(QStringLiteral("other"), tr("&Other Editor"))}) {
        const QString mode = m.first;
        QAction *ac = act(QStringLiteral("binderAffects_") + mode, m.second);
        ac->setCheckable(true);
        ac->setChecked(mode == QLatin1String("current"));
        ac->setData(mode);
        m_affectsGroup->addAction(ac);
        connect(ac, &QAction::triggered, this, [this, mode] { setBinderAffects(mode); });
    }
    {
        // 0.94.0: each tab under the name of its tooltip (the mnemonic is the letter given here)
        // 0.95.0 (item 102): the letter given is the English one; a translated name that lacks it gets the first letter
        // (a word start first) that no tab before it has, in any script (the menu repairs a clash when it opens)
        auto used = std::make_shared<QSet<QChar>>();
        auto named = [used](Inspector::Tab tab, QChar letter) {
            QString name = Inspector::tabName(tab);
            int i = -1;
            const int at = int(name.indexOf(letter, 0, Qt::CaseInsensitive));
            if (at >= 0 && !used->contains(name.at(at).toLower()))
                i = at;
            for (int pass = 0; pass < 2 && i < 0; ++pass)
                for (int k = 0; k < name.size() && i < 0; ++k) {
                    if (!name.at(k).isLetter() || used->contains(name.at(k).toLower()))
                        continue;
                    if (pass == 0 && k > 0 && name.at(k - 1).isLetterOrNumber())
                        continue;
                    i = k;
                }
            if (i < 0)
                return name; // (every letter is taken: no mnemonic)
            used->insert(name.at(i).toLower());
            name.insert(i, QLatin1Char('&'));
            return name;
        };
        const QList<QPair<Inspector::Tab, QString>> tabs = {{Inspector::Notes, named(Inspector::Notes, QLatin1Char('s'))},
                                                           {Inspector::Bookmarks, named(Inspector::Bookmarks, QLatin1Char('b'))},
                                                           {Inspector::Metadata, named(Inspector::Metadata, QLatin1Char('e'))},
                                                           {Inspector::Snapshots, named(Inspector::Snapshots, QLatin1Char('h'))},
                                                           {Inspector::Comments, named(Inspector::Comments, QLatin1Char('c'))},
                                                           {Inspector::MindMap, named(Inspector::MindMap, QLatin1Char('m'))},
                                                           {Inspector::Objects, named(Inspector::Objects, QLatin1Char('o'))}};
        for (const auto &t : tabs) {
            const Inspector::Tab tab = t.first;
            connect(act(QStringLiteral("inspect%1").arg(int(tab)), t.second), &QAction::triggered, this, [this, tab] {
                a[QStringLiteral("showInspector")]->setChecked(true);
                m_inspector->showTab(tab);
            });
        }
    }
    // 0.92.0: the fixed mind map from the menu (so that both can get shortcuts)
    connect(act(QStringLiteral("fixMindMap"), tr("&Fix the Mind Map of This Item")), &QAction::triggered, this,
            [this] { fixMindMap(m_inspector->item()); });
    connect(act(QStringLiteral("releaseMindMap"), tr("&Release the Fixed Mind Map")), &QAction::triggered, this,
            &MainWindow::releaseMindMap);
    // 0.90.1 (the usability review of 0.90.0, UR-07): the synopsis and the notes from the keyboard
    connect(act(QStringLiteral("goSynopsis"), tr("Go to S&ynopsis"), QString(), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Y)),
            &QAction::triggered, this, [this] {
                a[QStringLiteral("showInspector")]->setChecked(true);
                m_inspector->focusSynopsis();
            });
    connect(act(QStringLiteral("goNotes"), tr("Go to Document &Notes"), QString(), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_N)),
            &QAction::triggered, this, [this] {
                a[QStringLiteral("showInspector")]->setChecked(true);
                m_inspector->focusNotes();
            });

    // ---- window: layouts, quick reference windows
    connect(act(QStringLiteral("layoutSave"), tr("&Save Current Layout…"), QStringLiteral("document-save-as")),
            &QAction::triggered, this, [this] { saveLayoutAs(); });
    connect(act(QStringLiteral("layoutManage"), tr("&Manage Layouts…")), &QAction::triggered, this, [this] { manageLayouts(); });
    {
        QAction *fl = act(QStringLiteral("floatQuickRef"), tr("&Float Quick Reference Panels"), QStringLiteral("window-pin"));
        fl->setCheckable(true);
        fl->setChecked(AppSettings::instance().floatQuickRef);
        connect(fl, &QAction::triggered, this, [this](bool on) {
            AppSettings::instance().floatQuickRef = on;
            AppSettings::instance().save();
            applyQuickRefFloating();
        });
        connect(act(QStringLiteral("closeQuickRefs"), tr("&Close All Quick Reference Panels")), &QAction::triggered, this, [] {
            for (QWidget *w : QApplication::topLevelWidgets())
                if (auto *qr = qobject_cast<QuickRefWindow *>(w))
                    qr->close();
        });
    }

    // ---- format bar: the project's default text formatting
    connect(act(QStringLiteral("defaultTextFormatting"), tr("Pr&oject Formatting Settings…"), QStringLiteral("configure")),
            &QAction::triggered, this, withProject([this] {
                ProjectSettingsDialog dlg(m_project.get(), ProjectSettingsDialog::Formatting, this);
                dlg.exec();
            }));
    a[QStringLiteral("defaultTextFormatting")]->setToolTip(
        tr("Font, size, line spacing and indents of the text of the whole project"));
}

// ------------------------------------------------------------------ state updates

QString MainWindow::aboutText()
{
    QString version = QLatin1String(QB_APP_VERSION_SHOWN);   // "0.40.0 alpha"
    if (launcher::isOverlay())
        version += tr(" (program update; installed version %1)").arg(launcher::builtInVersion());
    // Windows (port, W3): what the Windows program and its add-ons ship differs from the AppImage
    return tr("<h2>%1 %2</h2><p>A writing studio for long texts: binder, corkboard, outliner, "
              "combined text, snapshots, mind maps, objects and compile.</p>"
              "<p>Built with Qt %3.</p>"
              "<p><b>Credits</b><br>Main Developer: Claude.AI w. Opus 5.5 Extra</p>"
              "<p><b>License</b><br>%1 is free software under the GNU General Public License, version 3 or any later "
              "version: anyone may use, copy, change and pass it on, as long as copies and changes stay under the "
              "same license and come with their source code. Versions before 0.100.0 were under the Apache License "
              "2.0. The license text and the NOTICE file, which names the project and its source, are the first entry "
              "of <b>Third-Party Licenses…</b>. Without warranty.</p>"
              "<p>The program uses parts of other projects, each under its own license; <b>Third-Party "
              "Licenses…</b> below (also in the Help menu) lists them with their full texts:</p>"
              "<ul><li>Qt, The Qt Company's own build for Windows, under the GNU LGPL version 3. Its libraries are "
              "the separate Qt6*.dll files and plugin folders beside the program; each can be replaced by another "
              "build of the same version.</li>"
              "<li>Hunspell (spelling, used under the Mozilla Public License 1.1) and zlib, built into the program.</li>"
              "<li>The spelling dictionaries for English and German from LibreOffice, unchanged: the German ones under "
              "the GNU GPL version 2 or 3, British English under the GNU LGPL, American English under the SCOWL "
              "license.</li>"
              "<li>Microsoft's Visual C++ runtime files, passed on unchanged under Microsoft's terms for "
              "redistributable code.</li></ul>"
              // (Windows 0.106.0: since Windows 0.93.0 the add-on brings the project's own build of FFmpeg, not Qt's)
              "<p>The add-ons for audio and video bring Qt Multimedia (GNU LGPL version 3). The add-on \"Extra Video "
              "and Audio Formats\" also brings FFmpeg's libraries (avcodec, avformat, avutil, swresample, swscale) in "
              "the project's own build without GPL or non-free parts, licensed under the GNU LGPL 2.1 or later and "
              "replaceable as separate DLL files; its notes name the version and how it was built. Whether a patent "
              "license is needed to play some of its formats depends on the country.</p>"
              "<p>The source code of these parts, as used, is in the release \"Third-party source code\" of %4.</p>"
              "<p>Scrivener and Scapple are products of Literature &amp; Latte. %1 is an independent program, not made "
              "by or connected with Literature &amp; Latte; it reads and writes their file formats so that your "
              "projects can move between the programs.</p>")
        .arg(QLatin1String(QB_APP_NAME), version, QLatin1String(qVersion()), QLatin1String(QB_APP_HOMEPAGE));
    return tr("<h2>%1 %2</h2><p>A writing studio for long texts: binder, corkboard, outliner, "
              "combined text, snapshots, mind maps, objects and compile.</p>"
              "<p>Built with Qt %3.</p>"
              "<p><b>Credits</b><br>Main Developer: Claude.AI w. Opus 5.5 Extra</p>"
              "<p><b>License</b><br>%1 is free software under the GNU General Public License, version 3 or any later "
              "version: anyone may use, copy, change and pass it on, as long as copies and changes stay under the "
              "same license and come with their source code. Versions before 0.100.0 were under the Apache License "
              "2.0. The license text and the NOTICE file, which names the project and its source, are the first entry "
              "of <b>Third-Party Licenses…</b>. Without warranty.</p>"
              "<p>The program uses parts of other projects (Qt, Hunspell, ICU, the Breeze icons and more), each under its "
              "own license. <b>Third-Party Licenses…</b> below (also in the Help menu) lists them with their full "
              "texts.</p>"
              "<p>The add-ons for audio and video use code of FFmpeg, licensed under the GNU LGPL 2.1 or later; its "
              "source code, as used, is in the release \"Third-party source code\" of %4.</p>"
              "<p>Scrivener and Scapple are products of Literature &amp; Latte. %1 is an independent program, not made "
              "by or connected with Literature &amp; Latte; it reads and writes their file formats so that your "
              "projects can move between the programs.</p>")
        .arg(QLatin1String(QB_APP_NAME), version, QLatin1String(qVersion()), QLatin1String(QB_APP_HOMEPAGE));
}

TextEditor *MainWindow::handwritingEditor() const { return m_active ? m_active->currentEditor() : nullptr; }

TextEditor *MainWindow::editor() const
{
    // focus in a notes editor or similar wins
    if (auto *fe = qobject_cast<TextEditor *>(QApplication::focusWidget()))
        return fe;
    // the text the keyboard was in last, while it is on the format bar or in a menu (0.21.1:
    // a click in the size field moved the keyboard there, and the main editor got the size
    // meant for the notes or the bookmarked text in the inspector)
    if (auto *last = qobject_cast<TextEditor *>(m_lastTextField.data()); last && last->isVisible() && last->isEnabled())
        return last;
    return m_active ? m_active->currentEditor() : nullptr;
}

// The mind map the format bar acts on (0.99.0): the one that has the keyboard, also while the keyboard is on a bar or in
// a popup; any other text field takes it away.
static QPointer<MindMapController> s_noteCtl;
NoteFormatTarget *noteTargetNow()
{
    QWidget *f = QApplication::focusWidget();
    if (f) {
        if (auto *t = NoteFormatTarget::forWidget(f)) {
            s_noteCtl = dynamic_cast<MindMapController *>(t);
            return t;
        }
        bool keep = f->window() && (f->window()->windowType() == Qt::Popup || qobject_cast<QMenu *>(f->window()));
        for (QWidget *w = f; w && !keep; w = w->parentWidget())
            keep = qobject_cast<QToolBar *>(w) != nullptr;
        if (!keep)
            s_noteCtl = nullptr;
    }
    if (s_noteCtl && s_noteCtl->view() && s_noteCtl->view()->isVisible())
        return s_noteCtl.data();
    return nullptr;
}

ObjectTextEdit *MainWindow::objectTextTarget() const
{
    QWidget *f = QApplication::focusWidget();
    if (auto *o = qobject_cast<ObjectTextEdit *>(f))
        return o->isReadOnly() ? nullptr : o;
    if (qobject_cast<TextEditor *>(f))
        return nullptr;
    if (auto *o = qobject_cast<ObjectTextEdit *>(m_lastTextField.data()); o && o->isVisible() && o->isEnabled() && !o->isReadOnly())
        return o;
    return nullptr;
}

bool MainWindow::objectFormat(const QString &key, ObjectTextEdit *o)
{
    // the commands that make sense for the text of an object (0.21.1)
    if (key == QLatin1String("bold"))
        o->toggle(ObjectTextEdit::Toggle::Bold);
    else if (key == QLatin1String("italic"))
        o->toggle(ObjectTextEdit::Toggle::Italic);
    else if (key == QLatin1String("underline"))
        o->toggle(ObjectTextEdit::Toggle::Underline);
    else if (key == QLatin1String("strike"))
        o->toggle(ObjectTextEdit::Toggle::Strike);
    else if (key == QLatin1String("highlight"))
        o->applyHighlight(o->highlightAtCursor().isValid() ? QColor() : (m_highlightBtn && m_highlightBtn->color().isValid()
                                                                             ? m_highlightBtn->color()
                                                                             : QColor(255, 236, 61)));
    else if (key == QLatin1String("textColor")) {
        const QColor now = o->textColorAtCursor();
        const QColor c = QColorDialog::getColor(now.isValid() ? now : o->palette().color(QPalette::Text), this);
        if (c.isValid())
            o->applyTextColor(c);
    } else if (key == QLatin1String("textColorAuto"))
        o->applyTextColor(QColor());
    else if (key == QLatin1String("clearFormat"))
        o->clearFormatting();
    else
        return false;
    o->setFocus();
    return true;
}

void MainWindow::updateActions()
{
    const bool has = m_project != nullptr;
    if (m_revisionList && m_revisionList->isVisible()) // 0.116.0: another document may be in the editor: its marks are shown
        m_revisionShow->start();
    refreshStatusBox(); // 0.103.1 (item 227): the Status toolbar follows the selection
    if (m_iconBar)
        for (QAction *ac : m_iconBar->actions())
            if (ac->objectName().startsWith(QLatin1String("iconBar_")))
                ac->setEnabled(has);
    for (const char *k : {"save", "saveTemplate", "backupNow", "backupTo", "importFiles", "importWebPage", "importSplit", "exportFiles",
                          "compile", "closeProject", "newText", "newFolder", "projectSettings", "settingsExport", "settingsImport", "targets", "keywords",
                          "statistics", "history", "emptyTrash", "deleteSnapshots", "checkProject", "series", "showProjectFolder", "projectSearch", "projectReplace", "findFormat",
                          "revisionPass", "revisionList",
                          "findFormatNext", "findFormatPrev", "trash", "duplicate",
                          "rename", "openOther", "quickRef", "split", "splitTitle", "merge", "toFolder", "toText", "group", "sheetToObject",
                          "includeCompile", "snapshot", "snapshotTitle", "bookmark", "reveal", "lock", "composition",
                          "viewText", "viewCork", "viewOutline", "moveUp", "moveDown", "moveLeft", "moveRight", "docLink",
                          "back", "forward", "prevDoc", "nextDoc", "printSettings", "openInEditor", "closeQuickRefs",
                          "defaultTextFormatting", "pageView", "pageSetup", "openCopyholder", "enclosingGroup", "inspect0", "inspect1", "inspect2", "inspect3", "inspect4", "inspect5", "inspect6",
                          "objectLink", "objectsWindow", "objectTemplates", "storyAppears", "storyPlot", "storyTime",
                          "resetIcon", "iconFromText", "manageIcons", "compareFile", "compareByChapter", "compareStepByStep",
                          "saveAs", "saveCopyScrivener", "saveCopyQuillbinder"})
        a[QLatin1String(k)]->setEnabled(has);
    // 0.100.0 (S-F06): a shared project this device may not change (Live Sync off, Reader role): nothing that changes it is offered
    if (has && m_project->follower() && m_project->follower()->isFixedReadOnly())
        for (const char *k : {"newText", "newFolder", "trash", "duplicate", "rename", "split", "splitTitle", "merge", "toFolder", "toText", "group",
                              "moveUp", "moveDown", "moveLeft", "moveRight", "sheetToObject", "emptyTrash", "importFiles", "importWebPage",
                              "importSplit"})
            a[QLatin1String(k)]->setEnabled(false);
    if (!has) { // 0.93.0 (with a project: on when the Back Up menu opens)
        a[QStringLiteral("moveOldBackups")]->setEnabled(false);
        a[QStringLiteral("moveOldBackups")]->setVisible(false);
    }
    // without a project there is no text to search, link, zoom or split, and no binder to go to
    // (their keys must not reach them either); the menus with nothing but such commands are off as a whole
    for (const char *k : {"find", "replace", "findNext", "findPrev", "useSelectionForFind", "selectAnnotation", "hyperlink",
                          "noSplit", "splitH", "splitV", "zoomIn", "zoomOut", "zoomReset", "focusBinder", "focusEditor", "switchEditor"})
        a[QLatin1String(k)]->setEnabled(has);
    for (QAction *top : menuBar()->actions())
        if (top->menu() && top->menu()->property("qbNeedsProject").toBool())
            top->setEnabled(has);
    a[QStringLiteral("citations")]->setEnabled(has && !AppSettings::instance().citationsApp.trimmed().isEmpty());
    // the synopsis and notes of the document the inspector shows (0.90.1)
    a[QStringLiteral("goSynopsis")]->setEnabled(has && m_inspector->item());
    a[QStringLiteral("goNotes")]->setEnabled(has && m_inspector->item());
    updateMindMapActions();
    m_quickSearch->setEnabled(has);
    updateToolActions();
    m_labelMenu->setEnabled(has);
    m_statusMenu->setEnabled(has);
    m_iconMenu->setEnabled(has);
    m_templateMenu->setEnabled(has);
    if (!has) {
        for (QAction *ac : m_rtfOnly + m_markdownOnly)
            ac->setVisible(false);
        return;
    }
    const auto items = actionItems();
    bool anyText = false, anyFolder = false, allInclude = !items.isEmpty();
    for (BinderItem *it : items) {
        anyText = anyText || it->type == ItemType::Text;
        anyFolder = anyFolder || it->type == ItemType::Folder;
        allInclude = allInclude && it->includeInCompile;
    }
    {
        bool canGroup = false, canSheet = false;
        for (BinderItem *it : items) {
            if (it->isRootFolder() || m_project->isInTrash(it))
                continue;
            canGroup = true;
            if (it->type == ItemType::Text && sheetObjectOf(it).isEmpty())
                canSheet = true;
        }
        a[QStringLiteral("group")]->setEnabled(canGroup);
        a[QStringLiteral("sheetToObject")]->setEnabled(canSheet && !m_project->objects()->schema().categories.isEmpty());
    }
    a[QStringLiteral("toFolder")]->setEnabled(anyText);
    a[QStringLiteral("toText")]->setEnabled(anyFolder);
    a[QStringLiteral("merge")]->setEnabled(items.size() > 1);
    a[QStringLiteral("includeCompile")]->setChecked(allInclude);
    a[QStringLiteral("back")]->setEnabled(m_active->canGoBack());
    a[QStringLiteral("forward")]->setEnabled(m_active->canGoForward());
    a[QStringLiteral("enclosingGroup")]->setEnabled(m_active->canGoToEnclosingGroup());
    a[QStringLiteral("lock")]->setChecked(m_active->isLocked());
    a[QStringLiteral("closeCopyholder")]->setEnabled(m_active->hasCopyholder());
    a[QStringLiteral("emptyTrash")]->setEnabled(!m_project->trash()->children.isEmpty());
    updateSnapshotAction();
    const bool rtf = m_project->storage == StorageFormat::Rtf;
    for (QAction *ac : m_rtfOnly)
        ac->setVisible(rtf);
    for (QAction *ac : m_markdownOnly)
        ac->setVisible(!rtf);
    updateViewButtons();
}

void MainWindow::updateViewButtons()
{
    m_updatingUi = true;
    const ViewMode m = m_active ? m_active->mode() : ViewMode::Empty;
    const bool group = m_active && m_active->isGroup();
    a[QStringLiteral("viewText")]->setIcon(icons::action(group ? QStringLiteral("view-pim-journal") : QStringLiteral("text-x-generic")));
    a[QStringLiteral("viewText")]->setText(group ? tr("&Combined Text") : tr("&Document"));
    a[QStringLiteral("viewText")]->setIconText(group ? tr("Combined Text") : tr("Document"));
    a[QStringLiteral("viewText")]->setChecked(m == ViewMode::Combined || (!group && m == ViewMode::Single));
    a[QStringLiteral("viewCork")]->setChecked(m == ViewMode::Corkboard);
    a[QStringLiteral("viewOutline")]->setChecked(m == ViewMode::Outliner);
    a[QStringLiteral("pageView")]->setChecked(m_project && m_project->docs()->pageViewSetting());
    a[QStringLiteral("typewriter")]->setChecked(AppSettings::instance().typewriterScrolling);
    a[QStringLiteral("scrivTitles")]->setChecked(AppSettings::instance().showTitlesInCombined);
    a[QStringLiteral("fixedWidth")]->setChecked(AppSettings::instance().fixedWidth);
    a[QStringLiteral("stamps")]->setChecked(AppSettings::instance().showStatusStamps);
    a[QStringLiteral("tintCards")]->setChecked(AppSettings::instance().tintCardsWithLabel);
    a[QStringLiteral("labelBinder")]->setChecked(AppSettings::instance().labelColorInBinder);
    a[QStringLiteral("labelIcons")]->setChecked(AppSettings::instance().labelColorInIcons);
    const bool cork = m == ViewMode::Corkboard, outline = m == ViewMode::Outliner;
    const int corkMode = m_active ? m_active->corkMode() : 0;
    a[QStringLiteral("corkFreeform")]->setEnabled(cork);
    a[QStringLiteral("corkFreeform")]->setChecked(cork && corkMode == int(Corkboard::Mode::Freeform));
    a[QStringLiteral("corkLabels")]->setEnabled(cork);
    a[QStringLiteral("corkLabels")]->setChecked(cork && corkMode == int(Corkboard::Mode::LabelThreads));
    a[QStringLiteral("corkCommit")]->setEnabled(cork && corkMode == int(Corkboard::Mode::Freeform));
    a[QStringLiteral("outlinerSynopsis")]->setEnabled(outline);
    a[QStringLiteral("outlinerSynopsis")]->setChecked(m_active && m_active->outliner()->showSynopsis());
    a[QStringLiteral("selectionAffectsOther")]->setEnabled(cork || outline);
    a[QStringLiteral("selectionAffectsOther")]->setChecked(m_active && m_active->selectionAffectsOther());
    a[QStringLiteral("selectionAffectsCopyholder")]->setEnabled((cork || outline) && m_active->hasCopyholder());
    a[QStringLiteral("selectionAffectsCopyholder")]->setChecked(m_active
                                                                && m_active->selectionAffects() == EditorPane::AffectsCopyholder);
    a[QStringLiteral("fullScreen")]->setChecked(isFullScreen());
    // printing: what the editor shows must be something that can go on paper
    const bool printable = canPrint();
    a[QStringLiteral("print")]->setEnabled(printable);
    a[QStringLiteral("printPreview")]->setEnabled(printable);
    m_updatingUi = false;
}

void MainWindow::updateFormatBar()
{
    checkFontOffer();
    updateScriptActions();
    if (NoteFormatTarget *nt = noteTargetNow()) {
        // the notes of a mind map (0.99.0): the controls that mean something for a note, the state of the selection
        if (auto *mc = dynamic_cast<MindMapController *>(nt))
            connect(mc, &MindMapController::formatStateChanged, this, &MainWindow::updateFormatBar, Qt::UniqueConnection);
        for (const char *k : {"bold", "italic", "underline", "strike", "superscript", "subscript", "highlight", "alignLeft",
                              "alignCenter", "alignRight", "alignJustify", "bullets", "numbers", "indent", "outdent",
                              "clearFormat", "comment", "footnote", "annotation", "inlineFootnote", "image", "textColor",
                              "textColorAuto", "showFonts", "fontBigger", "fontSmaller", "paragraph", "indentMore", "indentLess",
                              "resetParagraph", "copyFormat", "line100", "line109", "line115", "line120", "line150", "line200",
                              "insertDate", "insertTime", "pastePlain", "pasteKeep", "pasteFormat", "styleNew", "styleRedefine",
                              "insertTable", "tableRowAbove", "tableRowBelow", "tableColLeft", "tableColRight", "tableDeleteRows",
                              "tableDeleteCols", "tableDelete", "tableMerge", "tableSplit", "tableCellColor", "tableCellColorClear",
                              "tableProperties", "picture"})
            a[QLatin1String(k)]->setEnabled(nt->noteFormatEnabled(QLatin1String(k)));
        for (QAction *ac : m_styleActions)
            ac->setEnabled(false);
        m_styleCombo->setEnabled(false);
        m_fontCombo->setEnabled(false);
        m_sizeSpin->setEnabled(false);
        m_lineCombo->setEnabled(false);
        for (QToolButton *b : m_paraButtons)
            if (b)
                b->setEnabled(false);
        const NoteFormatState st = nt->noteFormatState();
        m_updatingUi = true;
        a[QStringLiteral("bold")]->setChecked(st.bold == 1);
        a[QStringLiteral("italic")]->setChecked(st.italic == 1);
        a[QStringLiteral("underline")]->setChecked(st.underline == 1);
        a[QStringLiteral("strike")]->setChecked(st.strike == 1);
        a[QStringLiteral("superscript")]->setChecked(false);
        a[QStringLiteral("subscript")]->setChecked(false);
        a[QStringLiteral("alignLeft")]->setChecked(st.align == 0);
        a[QStringLiteral("alignCenter")]->setChecked(st.align == 1);
        a[QStringLiteral("alignRight")]->setChecked(st.align == 2);
        a[QStringLiteral("alignJustify")]->setChecked(st.align == 3);
        m_updatingUi = false;
        updateColorButtons();
        return;
    }
    if (ObjectTextEdit *o = objectTextTarget()) {
        // the text of an object (0.21.1): bold, italic, underline, strikethrough, colors
        static const QSet<QString> objectKeys = {QStringLiteral("bold"), QStringLiteral("italic"), QStringLiteral("underline"),
                                                 QStringLiteral("strike"), QStringLiteral("highlight"), QStringLiteral("textColor"),
                                                 QStringLiteral("textColorAuto"), QStringLiteral("clearFormat")};
        for (const char *k : {"bold", "italic", "underline", "strike", "superscript", "subscript", "highlight", "alignLeft",
                              "alignCenter", "alignRight", "alignJustify", "bullets", "numbers", "indent", "outdent",
                              "clearFormat", "comment", "footnote", "annotation", "inlineFootnote", "image", "textColor",
                              "textColorAuto", "showFonts", "fontBigger", "fontSmaller", "paragraph", "indentMore", "indentLess",
                              "resetParagraph", "copyFormat", "line100", "line109", "line115", "line120", "line150", "line200",
                              "insertDate", "insertTime", "pastePlain", "pasteKeep", "pasteFormat", "styleNew", "styleRedefine",
                              "insertTable", "tableRowAbove", "tableRowBelow", "tableColLeft", "tableColRight", "tableDeleteRows",
                              "tableDeleteCols", "tableDelete", "tableMerge", "tableSplit", "tableCellColor", "tableCellColorClear",
                              "tableProperties", "picture"})
            a[QLatin1String(k)]->setEnabled(objectKeys.contains(QLatin1String(k)));
        for (QAction *ac : m_styleActions)
            ac->setEnabled(false);
        m_styleCombo->setEnabled(false);
        m_fontCombo->setEnabled(false);
        m_sizeSpin->setEnabled(false);
        m_lineCombo->setEnabled(false);
        for (QToolButton *b : m_paraButtons)
            if (b)
                b->setEnabled(false);
        m_updatingUi = true;
        a[QStringLiteral("bold")]->setChecked(o->isOn(ObjectTextEdit::Toggle::Bold));
        a[QStringLiteral("italic")]->setChecked(o->isOn(ObjectTextEdit::Toggle::Italic));
        a[QStringLiteral("underline")]->setChecked(o->isOn(ObjectTextEdit::Toggle::Underline));
        a[QStringLiteral("strike")]->setChecked(o->isOn(ObjectTextEdit::Toggle::Strike));
        m_updatingUi = false;
        updateColorButtons();
        return;
    }
    TextEditor *e = editor();
    const bool enabled = e != nullptr;
    for (const char *k : {"bold", "italic", "underline", "strike", "superscript", "subscript", "highlight", "alignLeft",
                          "alignCenter", "alignRight", "alignJustify", "bullets", "numbers", "indent", "outdent",
                          "clearFormat", "comment", "footnote", "annotation", "inlineFootnote", "image", "textColor",
                          "textColorAuto", "showFonts", "fontBigger", "fontSmaller", "paragraph", "indentMore", "indentLess",
                          "resetParagraph", "copyFormat", "line100", "line109", "line115", "line120", "line150", "line200",
                          "insertDate", "insertTime", "pastePlain", "pasteKeep"})
        a[QLatin1String(k)]->setEnabled(enabled);
    for (QAction *ac : m_styleActions)
        ac->setEnabled(enabled);
    a[QStringLiteral("styleNew")]->setEnabled(enabled && m_project);
    a[QStringLiteral("styleRedefine")]->setEnabled(enabled && m_project);
    m_styleCombo->setEnabled(enabled);
    m_fontCombo->setEnabled(enabled);
    m_sizeSpin->setEnabled(enabled);
    m_lineCombo->setEnabled(enabled);
    for (QToolButton *b : m_paraButtons)
        if (b)
            b->setEnabled(enabled);
    a[QStringLiteral("pasteFormat")]->setEnabled(enabled && TextEditor::hasCopiedFormatting());
    // tables and pictures (0.62): what the cursor is in
    {
        const bool editable = e && !e->isReadOnly();
        const bool inTable = editable && e->currentTable();
        a[QStringLiteral("insertTable")]->setEnabled(editable && !inTable);
        for (const char *k : {"tableRowAbove", "tableRowBelow", "tableColLeft", "tableColRight", "tableDeleteRows", "tableDeleteCols",
                              "tableDelete", "tableCellColor", "tableCellColorClear", "tableProperties"})
            a[QLatin1String(k)]->setEnabled(inTable);
        a[QStringLiteral("tableMerge")]->setEnabled(inTable && e->canMergeCells());
        a[QStringLiteral("tableSplit")]->setEnabled(inTable && e->canSplitCell());
        a[QStringLiteral("picture")]->setEnabled(editable && e->pictureAtCursor() >= 0);
    }
    if (!e) {
        // 0.109.0 (the audit of 2026-12-18, item 391): no text open (a folder on the corkboard, the outliner): the fields stay
        // empty instead of showing the font, size and spacing of a text that is not there
        m_updatingUi = true;
        m_styleCombo->setCurrentIndex(-1);
        m_fontCombo->clearFamily();
        if (QLineEdit *le = m_sizeSpin->findChild<QLineEdit *>())
            le->clear();
        m_lineCombo->setCurrentIndex(-1);
        if (m_lineCombo->isEditable())
            m_lineCombo->setEditText(QString());
        m_updatingUi = false;
        updateColorButtons();
        return;
    }
    m_updatingUi = true;
    const QString style = e->paragraphStyleAtCursor();
    const QString charStyle = e->characterStyleAtCursor();
    // The bar shows what is seen in the editor (0.40.3): bold from a heading's style is bold,
    // for all of the selection; a font, size, alignment or line spacing that differs within
    // the selection leaves its field empty. (0.40.1 to 0.40.2 showed only what was set by
    // hand; before 0.40.1 the character in front of the cursor decided.)
    const BarState st = e->barState();
    updateColorButtons(&st);
    a[QStringLiteral("bold")]->setChecked(st.toggles.bold);
    a[QStringLiteral("italic")]->setChecked(st.toggles.italic);
    a[QStringLiteral("underline")]->setChecked(st.toggles.underline);
    a[QStringLiteral("strike")]->setChecked(st.toggles.strike);
    a[QStringLiteral("superscript")]->setChecked(st.superscript);
    a[QStringLiteral("subscript")]->setChecked(st.subscript);
    a[QStringLiteral("alignLeft")]->setChecked(st.align == Qt::AlignLeft);
    a[QStringLiteral("alignCenter")]->setChecked(st.align == Qt::AlignHCenter);
    a[QStringLiteral("alignRight")]->setChecked(st.align == Qt::AlignRight);
    a[QStringLiteral("alignJustify")]->setChecked(st.align == Qt::AlignJustify);
    // several paragraph styles in the selection: the list stays empty
    const QString shownStyle = !charStyle.isEmpty() ? charStyle : e->paragraphStylesMixed() ? QStringLiteral("\x01") : style;
    m_styleCombo->setCurrentIndex(m_styleCombo->findData(shownStyle));
    if (m_stylesPanel && m_stylesPanel->isVisible())
        m_stylesPanel->setCurrent(style, charStyle);
    if (m_project) {
        if (st.family.isEmpty()) {
            m_fontCombo->clearFamily();
        } else {
            m_fontCombo->setFamily(st.family); // (0.111.0: the font the text names, also when this device does not have it)
        }
        if (!m_sizeSpin->hasFocus()) {
            if (st.size > 0) {
                m_sizeSpin->setValue(st.size);
            } else if (QLineEdit *le = m_sizeSpin->findChild<QLineEdit *>()) {
                le->clear(); // mixed sizes: an empty field, the value stays for the arrows
            }
        }
        int idx = -1;
        if (st.lineSpacing > 0)
            for (int i = 0; i < m_lineCombo->count(); ++i)
                if (qAbs(m_lineCombo->itemData(i).toDouble() - st.lineSpacing) < 0.005)
                    idx = i;
        m_lineCombo->setCurrentIndex(idx >= 0 ? idx : st.lineSpacing < 0 ? -1 : m_lineCombo->count() - 1);
    }
    m_updatingUi = false;
}

// ------------------------------------------------------------------ fonts and paragraphs

void MainWindow::showFontDialog(TextEditor *e)
{
    if (!e || !m_project)
        return;
    QTextCursor c = e->textCursor();
    QTextCharFormat cf = e->currentCharFormat();
    if (c.hasSelection()) {
        QTextCursor p(e->document());
        p.setPosition(c.selectionStart() + 1);
        cf = p.charFormat();
    }
    FontChoice cur;
    cur.spec = direct::charSpec(cf);
    // as the buttons show it: what is seen, for the whole selection (0.40.3; 0.40.1: set by hand)
    const ToggleState own = e->toggleState(false);
    cur.bold = own.bold;
    cur.italic = own.italic;
    cur.underline = own.underline;
    cur.strike = own.strike;
    QString sample = c.selectedText();
    if (sample.trimmed().isEmpty())
        sample = c.block().text();
    FontDialog dlg(cur, m_project->formatting, sample, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const FontChoice ch = dlg.choice();
    QTextCursor edit = e->textCursor();
    edit.beginEditBlock();
    // what was changed in the window is set for the whole selection (before 0.40.1 it was
    // switched over, judged by the character in front of the cursor)
    if (dlg.boldChanged())
        e->setBold(ch.bold);
    if (dlg.italicChanged())
        e->setItalic(ch.italic);
    if (dlg.underlineChanged())
        e->setUnderline(ch.underline);
    if (dlg.strikeChanged())
        e->setStrike(ch.strike);
    if (const int members = dlg.changedMembers())
        e->applyCharSpec(ch.spec, members);
    edit.endEditBlock();
    e->setFocus();
}

void MainWindow::showParagraphDialog(TextEditor *e)
{
    if (!e)
        return;
    ParagraphDialog dlg(e->paraSpecAtCursor(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    if (dlg.resetRequested())
        e->resetParagraphFormatting();
    else
        e->applyParaSpec(dlg.result());
    e->setFocus();
    for (EditorPane *p : m_panes)
        p->ruler()->update();
}

void MainWindow::convertToDefaultFormatting()
{
    QList<BinderItem *> items;
    for (BinderItem *it : actionItems())
        if (it->hasText())
            items << it;
    if (items.isEmpty()) {
        QMessageBox::information(this, tr("Text to Default Formatting"), tr("Select one or more text documents first."));
        return;
    }
    DefaultFormattingDialog dlg(items.size(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const bool fonts = dlg.removeFonts();
    const int bits = dlg.paragraphBits();
    if (!fonts && !bits)
        return;
    for (BinderItem *it : items) {
        snapshots::take(m_project.get(), it->id, tr("Before default formatting"));
        QTextDocument *doc = m_project->docs()->text(it->id);
        direct::removeDirect(doc, m_project->formatting, fonts, bits);
    }
    refreshInspector();
    updateFormatBar();
    for (EditorPane *p : m_panes)
        p->ruler()->update();
}

void MainWindow::applyFontFromBar(const direct::CharSpec &spec, int members)
{
    TextEditor *e = editor();
    if (!e || !members)
        return;
    const QTextCursor keep = e->textCursor();
    QTextCursor target = keep;
    if (!target.hasSelection()) {
        // without a selection the whole paragraph gets the font (one word would hardly be seen)
        target.movePosition(QTextCursor::StartOfBlock);
        target.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    }
    const QString paraStyle = e->paragraphStyleAtCursor();
    const QString charStyle = e->characterStyleAtCursor();
    if (target.hasSelection()) {
        e->setTextCursor(target);
        e->applyCharSpec(spec, members);
        e->setTextCursor(keep);
    } else {
        e->applyCharSpec(spec, members); // an empty paragraph: what is typed next
    }
    if (!m_project)
        return;
    // offer the same for the style of the text or for the whole project
    m_fontOffer = FontOffer();
    m_fontOffer.editor = e;
    m_fontOffer.doc = e->document();
    m_fontOffer.from = target.selectionStart();
    m_fontOffer.to = target.selectionEnd();
    m_fontOffer.members = members;
    m_fontOffer.spec = spec;
    m_fontOffer.character = !charStyle.isEmpty();
    m_fontOffer.style = m_fontOffer.character ? charStyle : paraStyle;
    QString what;
    if (members == direct::Family)
        what = tr("the font “%1”").arg(spec.family);
    else if (members == direct::Size)
        what = tr("the size %1 pt").arg(QLocale().toString(spec.size, 'g', 4));
    else
        what = tr("this font");
    if (!m_fontOffer.style.isEmpty()) {
        const QString shown = styles::find(m_project->formatting, m_fontOffer.style)
                                  ? styles::find(m_project->formatting, m_fontOffer.style)->name
                                  : m_fontOffer.style;
        m_fontScope->offer(tr("Changed here only. Use %1 for all “%2” text in the whole project?").arg(what, shown),
                           tr("Change the Style “%1”").arg(shown));
    } else {
        m_fontScope->offer(tr("Changed here only. Use %1 for all text of the project?").arg(what),
                           members == direct::Size ? tr("Use for All Text (Project Size)")
                                                   : tr("Use for All Text (Project Font)"));
    }
}

void MainWindow::checkFontOffer()
{
    if (!m_fontScope || m_fontScope->isHidden())
        return;
    TextEditor *e = editor();
    bool stays = e && e == m_fontOffer.editor && e->document() == m_fontOffer.doc && m_project;
    if (stays) {
        // as long as the cursor stays in the paragraphs that got the font
        const QTextCursor c = e->textCursor();
        QTextDocument *doc = e->document();
        const QTextBlock first = doc->findBlock(m_fontOffer.from);
        const QTextBlock last = doc->findBlock(m_fontOffer.to);
        stays = first.isValid() && last.isValid() && c.selectionStart() >= first.position()
                && c.selectionEnd() <= last.position() + last.length();
    }
    if (!stays)
        m_fontScope->hide();
}

void MainWindow::acceptFontOffer()
{
    if (!m_project)
        return;
    const FontOffer o = m_fontOffer;
    m_fontScope->hide();
    QString err;
    int n = 0;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (!o.style.isEmpty()) {
        StyleSheet sheet = styles::sheet(m_project->formatting);
        const int idx = sheet.indexOf(o.style);
        if (idx < 0) {
            QApplication::restoreOverrideCursor();
            return;
        }
        Style &s = sheet.styles[idx];
        if (o.members & direct::Family)
            s.chars.family = o.spec.family;
        if (o.members & direct::Size) {
            s.chars.size = o.spec.size;
            s.sizeAdjust = 0;
        }
        QApplication::restoreOverrideCursor();
        // commitStyles also gives the text that had the old font set by hand the style's new
        // one; it says so itself when a document could not be written
        commitStyles(sheet);
        QApplication::setOverrideCursor(Qt::WaitCursor);
    } else {
        const Formatting oldF = m_project->formatting;
        if (o.members & direct::Family)
            m_project->formatting.fontFamily = o.spec.family;
        if (o.members & direct::Size)
            m_project->formatting.fontSize = o.spec.size;
        m_project->docs()->applyFormatting();
        n = formatchange::followProject(m_project.get(), oldF, true, &err);
        m_project->notifySettingsChanged();
    }
    QApplication::restoreOverrideCursor();
    if (n < 0)
        QMessageBox::warning(this, tr("Format"), tr("Some documents could not be changed:\n%1").arg(err));
    refreshInspector();
    updateFormatBar();
    for (EditorPane *p : m_panes)
        p->ruler()->update();
    if (TextEditor *e = editor())
        e->setFocus();
}

void MainWindow::updateWindowTitle()
{
    if (!m_project)
        setWindowTitle(QStringLiteral(QB_APP_NAME));
    // "[*]": the changed mark while saves fail (0.70.0, audit B S-1)
    else if (AppSettings::instance().showFullPath) // File > Options > Appearance > General Interface (0.21)
        setWindowTitle(QDir::toNativeSeparators(m_project->folderPath())
                       + (m_project->scrivenerPath.isEmpty() ? QString() : tr(" (Scrivener format)"))
                       + QStringLiteral("[*] — ") + QStringLiteral(QB_APP_NAME));
    else
        setWindowTitle(m_project->title()
                       + (m_project->scrivenerPath.isEmpty() ? QString() : tr(" (Scrivener format)"))
                       + QStringLiteral("[*] — ") + QStringLiteral(QB_APP_NAME));
}

void MainWindow::updateTargetsDisplay()
{
    if (!m_quickSearch)
        return;
    auto footers = [this](int session, int sessionTarget, bool sessionChars, int draft, int draftTarget, bool draftChars) {
        for (EditorPane *pane : m_panes)
            if (pane)
                pane->setWritingProgress(session, sessionTarget, sessionChars, draft, draftTarget, draftChars);
    };
    if (!m_project) {
        m_quickSearch->draft = m_quickSearch->session = -1;
        m_quickSearch->update();
        footers(0, 0, false, 0, 0, false);
        return;
    }
    const Targets &t = m_project->targets;
    const int draft = t.draftChars ? m_project->draftCharCount() : m_project->draftWordCount();
    const int session = t.sessionChars ? m_project->sessionChars() : m_project->sessionWords();
    const int st = m_project->sessionTargetToday();
    // 0.94.0 (item 74): the two thin lines under the search field are an option (on at first)
    const bool lines = AppSettings::instance().progressUnderSearch;
    m_quickSearch->draft = lines && t.draftTarget != 0 ? targetmath::fill(draft, t.draftTarget) : -1;
    m_quickSearch->session = lines && st != 0 ? targetmath::sessionFill(session, st) : -1;
    QLocale loc;
    m_quickSearch->setToolTip(tr("Draft: %1 words · This session: %2 words%3")
                                  .arg(loc.toString(m_project->draftWordCount()), loc.toString(m_project->sessionWords()),
                                       t.draftTarget != 0 ? tr(" · Target: %1").arg(loc.toString(t.draftTarget)) : QString()));
    m_quickSearch->update();
    footers(session, st, t.sessionChars, draft, t.draftTarget, t.draftChars);
}

void MainWindow::applySettings()
{
    theme::apply();
    updateTargetsDisplay();
    const AppSettings &s = AppSettings::instance();
    SpellChecker::setEnabled(s.spellCheck);
    SpellChecker::setDisplay({s.spellIgnoreNumbers,
                              s.spellUnderline == QLatin1String("dots")   ? 1
                              : s.spellUnderline == QLatin1String("line") ? 2
                                                                          : 0,
                              s.noColorInlineAnnotations});
    if (s.spellCheck && !SpellChecker::instance().setLanguage(s.spellLanguage)) {
        const QStringList langs = SpellChecker::instance().availableLanguages();
        if (!langs.isEmpty())
            SpellChecker::instance().setLanguage(langs.contains(QStringLiteral("en_US")) ? QStringLiteral("en_US") : langs.first());
    }
    SpellChecker::rehighlightAll();
    if (m_project)
        m_project->setAutosaveDelay(qMax(1, s.autosaveSeconds) * 1000);
    sysinfo::refresh(m_project.get());
    a[QStringLiteral("showRuler")]->setChecked(s.showRuler);
    a[QStringLiteral("showInvisibles")]->setChecked(s.showInvisibles);
    TextEditor::setShowInvisibles(s.showInvisibles);
    for (EditorPane *p : m_panes) {
        p->updateRuler();
        p->textView()->applySettings();
        p->textView()->setTypewriter(s.typewriterScrolling);
        p->corkboard()->rebuild();
        p->refreshHeader();
    }
    icons::clearCache();
    icons::setLabelTint(s.labelColorInIcons);
    a[QStringLiteral("labelIcons")]->setChecked(s.labelColorInIcons);
    m_binder->tree()->viewport()->update();
    BinderModel::dropOnTextDocuments = s.dropOnTextDocuments;
    rebuildToolBars();
    installToolbarDropTargets();
    updateViewButtons();
    updateWindowTitle();
    a[QStringLiteral("citations")]->setEnabled(m_project && !s.citationsApp.trimmed().isEmpty());
    crash::setFreezeSeconds(qBound(10, s.freezeSeconds, 600));
}

void MainWindow::rebuildRecentMenu()
{
    m_recentMenu->clear();
    for (const QString &p : AppSettings::instance().recentProjects) {
        QAction *a = m_recentMenu->addAction(Project::nameOf(p), this, [this, p] { openProject(p); });
        a->setToolTip(p);
        a->setProperty("qbSensitive", true); // the crash report's recent actions never write the name of a project (REST-6)
    }
    if (m_recentMenu->isEmpty())
        m_recentMenu->addAction(tr("No recent projects"))->setEnabled(false);
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(tr("Clear List"), this, [] {
        AppSettings::instance().recentProjects.clear();
        AppSettings::instance().save();
    });
}

// ------------------------------------------------------------------ panes

EditorPane *MainWindow::otherPane(EditorPane *p) const { return p == m_panes[0] ? m_panes[1] : m_panes[0]; }

bool MainWindow::isSplit() const { return m_panes[1]->isVisible(); }

void MainWindow::setActivePane(EditorPane *p)
{
    if (!p || !p->isVisible())
        return;
    if (m_active == p) {
        return;
    }
    m_active = p;
    for (EditorPane *x : m_panes)
        x->setActive(x == m_active, isSplit());
    refreshInspector();
    updateViewButtons();
    updateActions();
    updateFormatBar();
}

void MainWindow::setSplit(Qt::Orientation o, bool on)
{
    if (!on) {
        if (m_active == m_panes[1]) {
            // keep what the active pane shows in the remaining pane
            m_panes[0]->showItems(m_panes[1]->items());
        }
        m_panes[1]->hide();
        m_active = m_panes[0];
    } else {
        m_editorSplit->setOrientation(o);
        if (!m_panes[1]->isVisible()) {
            m_panes[1]->show();
            m_panes[1]->setProject(m_project.get());
            if (m_project)
                m_panes[1]->showItems(m_active->items());
            const int total = o == Qt::Vertical ? m_editorSplit->height() : m_editorSplit->width();
            m_editorSplit->setSizes({total / 2, total / 2});
        }
        for (EditorPane *p : m_panes)
            p->setSplitIcon(o);
    }
    for (EditorPane *x : m_panes)
        x->setActive(x == m_active, isSplit());
    updateActions();
}

EditorPane *MainWindow::ensureOtherPane()
{
    if (!isSplit())
        setSplit(Qt::Vertical, true);
    return otherPane(m_active);
}

void MainWindow::loadInPane(EditorPane *pane, const QList<BinderItem *> &items)
{
    if (!pane || !m_project)
        return;
    pane->showItems(items);
    if (pane == m_active) {
        refreshInspector();
        if (m_liveSyncUi && items.size() == 1) // (0.111.0) a document that is opened by a link or a button is the chosen one, too
            liveSyncSelected(items.first()->id);
    }
    updateActions();
}

void MainWindow::refreshInspector()
{
    if (!m_project || !m_active)
        return;
    // Go to Synopsis / Go to Document Notes follow the inspector's document (0.90.1)
    struct Follow {
        MainWindow *w;
        ~Follow()
        {
            const bool item = w->m_inspector->item() != nullptr;
            w->a[QStringLiteral("goSynopsis")]->setEnabled(item);
            w->a[QStringLiteral("goNotes")]->setEnabled(item);
        }
    } follow{this};
    // the binder marks the document of the active editor while another one is selected
    {
        const QList<BinderItem *> shown = m_active->items();
        m_binder->setEditorItem(shown.size() == 1 ? shown.first() : nullptr);
    }
    if (TextEditor *held = m_active->focusedCopyholderEditor()) {
        // the keyboard is in the copyholder: its document is the one being worked on
        m_inspector->setItem(m_active->copyholderItem());
        m_inspector->setEditor(held);
        updateMindMapActions();
        return;
    }
    BinderItem *it = m_active->currentItem();
    m_inspector->setItem(it);
    updateMindMapActions();
    noteWorkChange();   // 0.92.0 (the shown lock): another document is open here
    TextEditor *ed = m_active->currentEditor();
    if (!ed && it && it->hasText()) {
        // inspector comments need an editor on the document: use the text view if any
        for (TextEditor *e : m_active->textView()->editors())
            if (e->item() == it)
                ed = e;
    }
    m_inspector->setEditor(ed);
    // comments and footnotes of several documents (0.17): those of a folder and
    // what is below it, those shown in combined text, or those of a document no editor shows
    QList<BinderItem *> scope;
    if (m_active->mode() == ViewMode::Combined) {
        for (TextEditor *e : m_active->textView()->editors())
            if (e->item() && !scope.contains(e->item()))
                scope << e->item();
        if (scope.size() < 2)
            scope.clear();
    } else if (it && it->isContainer()) {
        std::function<void(BinderItem *)> walk = [&](BinderItem *b) {
            if (b->hasText())
                scope << b;
            for (BinderItem *c : b->children)
                walk(c);
        };
        walk(it);
        if (scope.isEmpty())
            scope << it; // "no comments" rather than the comments of another document
    } else if (it && it->hasText() && !ed) {
        scope << it;
    }
    m_inspector->setCommentScope(scope);
}

// ------------------------------------------------------------------ project lifecycle

QString MainWindow::projectFileFilter()
{
    return tr("All projects (*%1 *.scrivx);;%2 projects (*%1);;Scrivener projects (*.scrivx)")
        .arg(QLatin1String(QB_PROJECT_FILE_SUFFIX), QLatin1String(QB_APP_NAME));
}

bool MainWindow::openProject(const QString &path)
{
    if (scrivener::isScrivenerPath(path) || !ScrivenerImporter::findScrivx(path).isEmpty())
        return openScrivenerProject(path);
    const QString file = Project::resolveProjectFile(path);
    if (file.isEmpty() || !QFileInfo::exists(file)) {
        // item 190: a project on a drive that is not connected stays in the list of recent projects
        cannotOpen(path.endsWith(QLatin1String(QB_PROJECT_FILE_SUFFIX)) && !QFileInfo(path).isDir() ? QFileInfo(path).absolutePath() : path,
                   tr("No project was found at\n%1").arg(QDir::toNativeSeparators(path)) + QLatin1String("\n\n")
                       + tr("If it is on a drive that is not connected, connect the drive and try again. File > New Project > "
                            "Recent Projects can look for it elsewhere or take it off the list."));
        return false;
    }
    if (m_project && QFileInfo(m_project->indexPath()) == QFileInfo(file))
        return true;
    // lock check: another window, or another computer through a sync program (0.64: who, since when)
    // 0.99.0 (Live Sync): a shared project has the service's locks instead; the sync program's lock is not used
    bool liveHostedHere = false;
    QString liveHostName;
    bool liveShared = liveSyncShared(file, &liveHostedHere, &liveHostName);
    // 0.103.1 (item 222): a project that this device hosts opens as any project while Live Sync is switched off on this device (nobody
    // reaches it through this device meanwhile). What is changed now reaches the others when Live Sync hosts it again: the list of its
    // files is kept first (collab::HostSession::recordOfflineBase), and the host publishes what differs from it.
    // (rc8, item 274: a service that was switched off in this session is no service: liveSyncRunning)
    const bool hostedOffline = liveShared && liveHostedHere && !liveSyncRunning() && !livesync::switchOn();
    if (hostedOffline)
        liveShared = false;
    if (!liveShared && !confirmLock(QFileInfo(file).absolutePath() + QLatin1String("/settings/lock")))
        return false;
    // 0.99.0 (item 113): an encrypted project is unlocked first (the passphrase kept on this device, else asked), or the
    // writer is told that the key is not here (with Import Keys); nothing in the project is changed until then. A
    // conversion of its files that was cut off is finished first (the project opens also when that fails).
    const QString folder = QFileInfo(file).absolutePath();
    if (!ui::unlockForFolder(this, folder, tr("Open Project"))) {
        const crypto::Access a = crypto::accessFor(folder); // (it has said why; a passphrase that was not given is no reason to leave a project)
        if (liveShared && !liveHostedHere && (a == crypto::Access::NoSecretKey || a == crypto::Access::PublicKeyMissing || a == crypto::Access::MarkerDamaged))
            cannotOpen(folder, QString());
        return false;
    }
    if (!liveShared && !hostedOffline) {
        // 0.114.0: the folder of a shared project that was moved or copied by hand
        QString other;
        switch (livesync::askElsewhere(this, liveSyncListDir(), folder, &other)) {
        case livesync::OpenAs::Cancel: return false;
        case livesync::OpenAs::Shared: return openProject(folder);
        case livesync::OpenAs::OtherFolder: return openProject(other);
        case livesync::OpenAs::Here: break;
        }
    }
    QString conversionNote;
    if (!ui::finishConversion(this, folder, &conversionNote, liveShared || hostedOffline) && !conversionNote.isEmpty() && !QB_TEST_ENV_SET("QB_NO_DIALOGS")) {
        QMessageBox box(QMessageBox::Warning, tr("Open Project"), conversionNote, QMessageBox::Ok, this);
        box.setObjectName(QStringLiteral("conversionNotFinished"));
        box.exec();
    }
    // saved by a newer version with something this version would lose (an encrypted project file: read decrypted)
    QString needs;
    {
        vault::Scope encrypted(folder);
        needs = Project::neededVersion(file);
    }
    if (!needs.isEmpty() && Project::compareVersionText(needs, QStringLiteral(QB_APP_VERSION)) > 0) {
        QMessageBox box(QMessageBox::Warning, tr("Open Project"),
                        tr("This project was saved by a newer version of %1. It uses things that version %2 does not know "
                           "(it needs version %3 or later).\n\nIf you work on it here, parts of it can be lost when it is "
                           "saved. Better switch to the newer version first (Help > Add-ons and Updates > Add-on Manager), or work on a copy of "
                           "the project.")
                            .arg(QStringLiteral(QB_APP_NAME), QStringLiteral(QB_APP_VERSION), needs),
                        QMessageBox::NoButton, this);
        box.setObjectName(QStringLiteral("newerProjectWarning"));
        QPushButton *open = box.addButton(tr("Open Anyway"), QMessageBox::AcceptRole);
        box.setDefaultButton(box.addButton(QMessageBox::Cancel));
        box.exec();
        if (box.clickedButton() != open)
            return false;
    }
    if (m_project && !closeProject())
        return false;
    if (!m_project)
        m_offFollower.reset();
    const bool awake = !liveShared || liveSyncWakeFor(file); // 0.103.0 (item 212): Live Sync starts with the first shared project
    if (hostedOffline) {
        QString baseErr;
        if (!collab::HostSession::recordOfflineBase(folder, &baseErr)) // (a folder that takes no file: nothing can be saved there either)
            std::fprintf(stderr, "Live Sync: the list of a hosted project's files could not be kept: %s\n", qPrintable(baseErr));
    } else if (liveShared && !liveSyncRunning() && (!awake || !livesync::switchOn())) // 0.99.0 (AU-15): Live Sync is off: no service is started
        liveSyncOpenWithoutService(!awake, liveHostName);
    else if (liveShared && !liveSyncBegin(file)) // 0.99.0 (Live Sync): the window is a follower of the service
        return false;
    QString err;
    auto p = Project::open(file, &err, liveSyncFollower());
    if (!p && QFile::exists(Project::spareCopyOf(file))) {
        // the project file is damaged: the copy kept when the project last opened (0.20)
        QMessageBox box(QMessageBox::Warning, tr("Open Project"),
                        tr("The project file cannot be read:\n%1\n\nThere is a copy of it from %2, the last time the project "
                           "opened. Use that copy? Changes to the binder made since then (titles, order, labels ...) are "
                           "missing in it; the texts of the documents are not affected. The damaged file is kept.")
                            .arg(err, QFileInfo(Project::spareCopyOf(file)).lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))),
                        QMessageBox::NoButton, this);
        box.setObjectName(QStringLiteral("spareCopyQuestion"));
        QPushButton *use = box.addButton(tr("Use the Copy"), QMessageBox::AcceptRole);
        use->setObjectName(QStringLiteral("useSpareCopy"));
        box.setDefaultButton(box.addButton(QMessageBox::Cancel));
        box.exec();
        if (box.clickedButton() != use)
            return false;
        QString keptAs;
        if (!Project::restoreSpareCopy(file, &keptAs, &err)) {
            QMessageBox::warning(this, tr("Open Project"), err);
            return false;
        }
        p = Project::open(file, &err, liveSyncFollower());
        if (p) {
            p->openNotice = tr("The project was opened from the copy of its project file. The damaged file is kept as %1.").arg(keptAs);
            QString folder;
            if (const int n = p->recoverUnlistedDocuments(&folder))
                p->openNotice += QLatin1Char(' ')
                                 + tr("%n document(s) written after that copy (is|are) in the folder \u201c%1\u201d of Research.", nullptr, n)
                                       .arg(folder);
        }
    }
    if (!p) {
        liveSyncEnd();
        cannotOpen(folder, err);
        return false;
    }
    if (liveShared && !liveHostedHere)
        if (collab::RegistryEntry e; collab::Registry(liveSyncListDir()).findByFolder(folder, &e))
            livesync::liveSyncControl().noteCannotOpen(e.uuid, false); // (0.115.0)
    QString notice = p->openNotice;
    if (!adoptProject(std::move(p))) {
        liveSyncEnd();
        return false;
    }
    m_hostedOffline = hostedOffline;
    // 0.109.0 (the audit of 2026-12-18, item 377): a project folder copied by hand gets a backup ID of its own (not a Live Sync
    // copy: its folder belongs to the shared project)
    if (m_project && !m_project->isFollower())
        if (const QString told = backup::claimId(m_project.get()); !told.isEmpty())
            notice += (notice.isEmpty() ? QString() : QStringLiteral("\n\n")) + told;
    // object files that could not be read (0.20): they stay as they are, the writer is told
    if (m_project && !m_project->objects()->warnings().isEmpty())
        notice += (notice.isEmpty() ? QString() : QStringLiteral("\n\n")) + m_project->objects()->warnings().join(QLatin1Char('\n'));
    if (m_project && !m_project->objects()->world()->problem().isEmpty()) // 0.116.0
        notice += (notice.isEmpty() ? QString() : QStringLiteral("\n\n")) + m_project->objects()->world()->problem();
    if (m_project)
        if (const QString told = bringBackCutOffCleanup(); !told.isEmpty())
            notice += (notice.isEmpty() ? QString() : QStringLiteral("\n\n")) + told;
    if (!notice.isEmpty() && !QB_TEST_ENV_SET("QB_NO_DIALOGS")) {
        QMessageBox box(QMessageBox::Information, tr("Open Project"), notice, QMessageBox::Ok, this);
        box.setObjectName(QStringLiteral("openNotice"));
        box.exec();
    }
    if (m_project && !QB_TEST_ENV_SET("QB_NO_DIALOGS"))
        askAboutOldCleanup();
    return true;
}

bool MainWindow::adoptProject(std::unique_ptr<Project> p, bool isNew)
{
    if (!p)
        return false;
    if (m_project && !closeProject())
        return false;
    m_project = std::move(p);
    m_uiReady = false; // (item 380: until restoreUiState() below)
    // 0.111.0: the fonts the project brings are known before its texts are laid out (a moment at most; the rest follows)
    m_fontsLeft = projectfonts::addAll(m_project->folderPath(), 150);
    Project *proj = m_project.get();
    ui::connectWindow(this); // 0.99.0: File > Options > Encryption and Import Keys act on this window's project
    // 0.93.0 (to-do item 39): documents that no editor shows are unloaded a moment after others were read (the
    // store decides which; this tells it which are shown, in every window and place, and that a dialog is open)
    proj->docs()->setShownProbe([](QSet<const QTextDocument *> *shown) {
        if (QApplication::activeModalWidget())
            return false;
        for (QWidget *w : QApplication::allWidgets()) {
            if (auto *te = qobject_cast<QTextEdit *>(w))
                shown->insert(te->document());
            else if (auto *pe = qobject_cast<QPlainTextEdit *>(w))
                shown->insert(pe->document());
        }
        for (QWidget *top : QApplication::topLevelWidgets())
            for (DocMirror *m : top->findChildren<DocMirror *>())
                if (m->source())
                    shown->insert(m->source());
        return true;
    });
    palette::setProject(proj); // the label colors in every color choice (0.21)
    // every project keeps its own look (0.40.2): a project opened for the first time by this
    // version keeps the look it had, a new one gets the look for new projects
    look::activate(proj, look::settle(proj, isNew));
    // 0.62: the project's own settings (File > Options, "This project") over the program's
    settingslayer::activate(settingslayer::fileFor(proj->settingsDir()));
    if (!m_liveSync)         // (0.99.0: a shared project has Live Sync's locks instead)
        takeLocks();         // 0.64: names this computer, renewed every few minutes
    connectSyncSafety(proj); // versions kept on conflicts, texts not arrived yet
    proj->setAutosaveDelay(qMax(1, AppSettings::instance().autosaveSeconds) * 1000);
    // the automatic save writes in a thread of its own, so a slow disk does not hold up typing (design decision 10; the
    // project itself leaves it out for a shared project and one in Scrivener format)
    proj->setBackgroundWrites(true);
    // a project imported from Scrivener by a version before 0.14.0 still has Scrivener's style
    // marks ("<$Scr_H::1>Title<!$Scr_H::1>") as text: taken out before anything shows it (0.21.2)
    if (const int fixed = ScrivenerImporter::removeLeftoverMarkers(proj); fixed > 0) {
        QTimer::singleShot(0, this, [this, fixed] {
            showStatusNote(tr("Scrivener's style marks were taken out of %Ln document(s).", "", fixed), 15000);
        });
    }
    // 0.81.2: custom metadata values an earlier import kept in Scrivener's form (a box "Yes", a date with its time)
    ScrivenerImporter::fixOldCustomValues(proj);
    // File > Options > Editing: the editors open with the zoom they had, or with the default text zoom (0.21)
    if (!AppSettings::instance().reloadZoom || !proj->uiState.contains(QStringLiteral("zoom")))
        proj->docs()->setZoom(zoom::defaultFactor(QLatin1String(zoom::kEditor)));
    m_editedSinceSave.clear();
    m_changedSinceOpen.clear();
    connect(proj->docs(), &DocumentStore::textEdited, this, [this](const QString &id) {
        m_editedSinceSave.insert(id);
        // 0.92.0 (the shown lock): the first change of a document here is told to other devices
        if (!m_changedSinceOpen.contains(id)) {
            m_changedSinceOpen.insert(id);
            noteWorkChange();
        }
        queueAutoTitle(id);
    });
    m_autoTitlePending.clear();
    queueUntitledDocuments(); // documents named "Untitled" that have text (0.40.3)
    m_binder->setProject(proj);
    for (EditorPane *pane : m_panes)
        pane->setProject(proj);
    m_inspector->setProject(proj);
    rebuildIconBar(); // the project may have icons of its own in the bar
    rebuildLabelBar(); // ... and its own labels
    connect(proj, &Project::countsChanged, this, &MainWindow::updateTargetsDisplay);
    connect(proj, &Project::itemChanged, this, [this] { refreshStatusBox(); }); // (0.103.1: a status set elsewhere)
    connect(proj, &Project::settingsChanged, this, [this] {
        rebuildLabelBar();
        updateTargetsDisplay();
        updateActions();
        m_binder->refreshCollections();
    });
    connect(proj, &Project::stylesChanged, this, &MainWindow::refreshStyleUi);
    connect(proj, &Project::scriptFormatChanged, this, [this] {
        rebuildScriptActions();
        for (EditorPane *p : m_panes)
            if (p)
                p->updateFooter();
    });
    refreshStyleUi();
    rebuildScriptActions();
    connect(proj, &Project::titleChanged, this, &MainWindow::updateWindowTitle);
    // 0.99.0 (audit AU-01): a read that finds the key locked asks for the passphrase (the box of the project's opening)
    DocumentStore::setUnlockHandler([this](const QString &folder) {
        return ui::unlockForFolder(this, folder, tr("Unlock the Key"));
    });
    // a text file that is there but cannot be read: shown empty, read-only, never saved over (0.20)
    connect(proj->docs(), &DocumentStore::unreadableFile, this,
            [this](const QString &id, bool notes, const QString &path, const QString &err) {
                BinderItem *it = m_project ? m_project->item(id) : nullptr;
                const QString title = it ? it->title : id;
                QTimer::singleShot(0, this, [this, title, notes, path, err] {
                    if (err == DocumentStore::lockedKeyText()) {
                        // 0.99.0 (audit AU-01): the key is locked: no advice about permissions or the drive
                        QMessageBox box(QMessageBox::Warning, tr("Document Cannot Be Read"),
                                        tr("The %1 of \"%2\" cannot be read because the key is locked.\n\nIt is shown empty "
                                           "and cannot be edited, so that the file is not overwritten. Close the project and "
                                           "open it again, then enter the passphrase.")
                                            .arg(notes ? tr("notes") : tr("text"), title),
                                        QMessageBox::Ok, this);
                        box.setObjectName(QStringLiteral("lockedDocumentNotice"));
                        box.exec();
                        return;
                    }
                    QMessageBox box(QMessageBox::Warning, tr("Document Cannot Be Read"),
                                    tr("The %1 of \"%2\" cannot be read (%3):\n%4\n\nIt is shown empty and cannot be "
                                       "edited, so that the file is not overwritten. Check the file's permissions or the "
                                       "drive it is on, then close and reopen the project.")
                                        .arg(notes ? tr("notes") : tr("text"), title, err, path),
                                    QMessageBox::Ok, this);
                    box.setObjectName(QStringLiteral("unreadableDocumentNotice"));
                    box.exec();
                });
            });
    // 0.70.0 (audit A F-04, F-05): a damaged file, or one in another character encoding: shown as read,
    // read-only, never written; told without taking the keyboard
    connect(proj->docs(), &DocumentStore::damagedFile, this,
            [this](const QString &id, bool notes, const QString &path, const QString &why) {
                BinderItem *it = m_project ? m_project->item(id) : nullptr;
                const QString title = it ? it->title : id;
                QTimer::singleShot(0, this, [this, title, notes, path, why] {
                    auto *box = new QMessageBox(
                        QMessageBox::Warning, tr("Document Opened Read-Only"),
                        tr("The %1 of \"%2\" cannot be read as it should: %3.\n%4\n\nIt is shown as well as it could "
                           "be read, and it cannot be edited, so that the file is not changed. To keep working on the "
                           "text, select it, copy it, and paste it into a new document; or repair the file (save it in "
                           "UTF-8 in the program that wrote it), then close and reopen the project.")
                            .arg(notes ? tr("notes") : tr("text"), title, why, path),
                        QMessageBox::Ok, this);
                    box->setObjectName(QStringLiteral("damagedDocumentNotice"));
                    box->setAttribute(Qt::WA_DeleteOnClose);
                    showWithoutTakingKeys(box, box->button(QMessageBox::Ok));
                });
            });
    // 0.81.1 (audit of 0.81.0, F-01): a document whose file cannot be read was changed by a command all the same: its
    // file is not written over, and the changed text was kept aside (or could not be)
    connect(proj->docs(), &DocumentStore::changeKeptAside, this, [this](const QString &id, bool notes, const QString &copy) {
        BinderItem *it = m_project ? m_project->item(id) : nullptr;
        const QString title = it ? it->title : id;
        const QString msg =
            copy.isEmpty()
                ? tr("The %1 of \"%2\" was changed, but it cannot be saved: its file cannot be read, and such a file is never "
                     "written over. The change could not be kept as a copy either (is the disk full?); it exists only in "
                     "this window. Copy the text into a new document to keep it.")
                      .arg(notes ? tr("notes") : tr("text"), title)
                : tr("The %1 of \"%2\" was changed, but it is not saved in its place: its file cannot be read, and such a "
                     "file is never written over. The changed text was kept as a copy:\n%3\n\nOpen it in a word processor, or "
                     "repair the document (Roll Back to a snapshot in the inspector) and take the change over.")
                      .arg(notes ? tr("notes") : tr("text"), title, QDir::toNativeSeparators(copy));
        m_lastChangeKeptAside = msg;
        QTimer::singleShot(0, this, [this, msg] {
            auto *box = new QMessageBox(QMessageBox::Warning, tr("Change Not Saved in Place"), msg, QMessageBox::Ok, this);
            box->setObjectName(QStringLiteral("changeKeptAsideNotice"));
            box->setAttribute(Qt::WA_DeleteOnClose);
            showWithoutTakingKeys(box, box->button(QMessageBox::Ok));
        });
    });
    // 0.70.0 (audit B F-4): control characters (from pasted data) are left out when a text is stored
    connect(proj->docs(), &DocumentStore::charactersLeftOut, this, [this](const QString &id, bool notes, int count) {
        BinderItem *it = m_project ? m_project->item(id) : nullptr;
        showStatusNote(tr("%n control character(s) in the %1 of \"%2\" cannot be stored and were left out.", nullptr, count)
                                     .arg(notes ? tr("notes") : tr("text"), it ? it->title : id),
                                 15000);
    });
    connect(proj, &Project::saveFailed, this, [this](const QString &err) {
        // 0.64.1 (audit C-4): Scrivener opened the .scriv: told once per lock, then in the status bar
        if (m_project && !m_project->scrivenerLockRefused.isEmpty()) {
            showStatusNote(tr("Not written into the Scrivener project while Scrivener has it open (%1).")
                                         .arg(m_project->scrivenerLockWho),
                                     15000);
            static QString told;
            if (told == m_project->scrivenerLockRefused)
                return;
            told = m_project->scrivenerLockRefused;
            QMessageBox *box = new QMessageBox(QMessageBox::Warning, tr("Scrivener Has the Project Open"), err, QMessageBox::Ok, this);
            box->setObjectName(QStringLiteral("scrivenerLockNotice"));
            box->setAttribute(Qt::WA_DeleteOnClose);
            box->open();
            return;
        }
        noteSaveFailed(err); // 0.70.0 (audit A S-01): sign, new attempts, a notice that does not take the keyboard
    });
    connect(proj, &Project::saved, this, &MainWindow::noteSaved);
    // 0.70.0 (audit A U-01): mind map boards not saved go into the emergency copy with the texts
    proj->emergencyExtra = [proj](const QString &dir, QString *error, CopyTally *tally) {
        int n = mindmaps::writeUnsaved(proj, dir, error, tally);
        if (const story::Board *board = story::Board::existing(proj))
            n += board->writeUnsaved(dir, tally); // 0.116.0: plot notes, dates, who appears where
        return n;
    };
    connect(story::Board::of(proj), &story::Board::saveFailed, this, [this](const QString &why) {
        showStatusNote(tr("The notes of the story window could not be saved. They stay here, and saving is tried again every ten seconds. (%1)").arg(why), 0);
    });
    // 0.64.1: a document deleted for good leaves every pane that shows it (Empty Trash does this
    // itself; any other way of deleting now does it too)
    connect(proj->model(), &BinderModel::itemsAboutToBeDeleted, this, [this](const QList<BinderItem *> &gone) {
        for (EditorPane *pane : std::as_const(m_panes)) {
            if (BinderItem *held = pane->copyholderItem(); held && gone.contains(held))
                pane->closeCopyholder();
            bool shows = false;
            for (BinderItem *it : pane->items())
                shows = shows || gone.contains(it);
            if (shows)
                pane->showItems({}, false);
        }
    });
    connect(proj->model(), &BinderModel::filesDropped, this, [this](BinderItem *parent, int row, const QList<QUrl> &urls) {
        importDropped(parent, row, urls);
    });
    // 0.109.0 (item 376): items dragged in the binder: one undo step
    connect(proj->model(), &BinderModel::itemsAboutToMove, this, [this](const QList<BinderItem *> &items) { m_dragBefore = placesOf(items); });
    connect(proj->model(), &BinderModel::itemsMoved, this, [this](const QList<BinderItem *> &items) {
        pushMoveStep(tr("Move"), m_dragBefore, items);
        m_dragBefore.clear();
    });
    connect(proj->model(), &BinderModel::textDropped, this,
            [this](BinderItem *parent, int row, const QString &text, const QByteArray &rtf) {
                // text dragged into the binder becomes a new document (the text stays where it came from)
                if (text.trimmed().isEmpty())
                    return;
                const QString firstLine = text.trimmed().section(QLatin1Char('\n'), 0, 0);
                BinderItem *it = m_project->model()->createItem(parent, row, ItemType::Text,
                                                                text::previewText(firstLine, 40).remove(QChar(0x2026)));
                if (!it)
                    return;
                if (!rtf.isEmpty()) {
                    // from one of our editors or a word processor: with its formatting
                    QTextDocument tmp;
                    rtf::ReadOptions o;
                    o.keepFormatting = true;
                    rtf::read(rtf, &tmp, m_project->formatting, o);
                    m_project->docs()->setContent(it->id, &tmp);
                } else {
                    templates::setMarkdown(m_project.get(), it, md::fromPlainText(text));
                }
                m_updatingUi = true;
                m_binder->select({it}, false);
                m_updatingUi = false;
            });
    auto structural = [this] {
        QTimer::singleShot(0, this, [this] {
            for (EditorPane *pane : m_panes)
                pane->refresh();
            updateActions();
        });
    };
    connect(proj->model(), &QAbstractItemModel::rowsMoved, this, structural);
    connect(proj->model(), &QAbstractItemModel::rowsRemoved, this, structural);
    connect(proj->model(), &QAbstractItemModel::rowsInserted, this, structural);

    clearBinderSteps();
    AppSettings::instance().addRecent(proj->displayFile());
    AppSettings::instance().lastProjectDir = QFileInfo(proj->displayFolder()).absolutePath();
    AppSettings::instance().save();
    // for crash reports: which project, and how it is kept
    // (0.100.0, AU-05: the note names the project by its ID, not its title; an encrypted project is not named at all)
    crash::setSessionProject(proj->isEncrypted() ? QString() : proj->displayFile());
    crash::note(QStringLiteral("project opened: #%1 (%2 items)").arg(backup::projectId(proj)).arg(proj->allItems().size()));
    sysinfo::refresh(proj);
    restoreUiState();
    revisionProjectOpened(); // 0.116.0 (after it: a tab that this project does not need is not in front)
    m_uiReady = true;
    updateWindowTitle();
    updateTargetsDisplay();
    updateActions();
    // 0.65.0 (audit F19): a save that was cut off last time was finished or dropped at the opening: told once
    if (!proj->saveRecoveryText().isEmpty()) {
        m_lastSaveRecovery = proj->saveRecoveryText();
        proj->clearSaveRecoveryText();
        if (!QB_TEST_ENV_SET("QB_NO_DIALOGS")) {
            auto *box = new QMessageBox(QMessageBox::Information, tr("Interrupted Save"), m_lastSaveRecovery, QMessageBox::Ok, this);
            box->setAttribute(Qt::WA_DeleteOnClose);
            box->setObjectName(QStringLiteral("saveRecoveryNotice"));
            QTimer::singleShot(0, box, [box] { box->open(); });
        }
    }
    // 0.81.0 (audit of 0.80.0, S-03): the backup the closing would have made, when the program was ended by a signal
    // 0.93.0: the note is removed only when this backup was made (in the folder, or waiting in the work folder); a
    // backup that failed (or could not be tried) leaves it for the next opening
    const bool markedDue = backup::isDue(proj->displayFile());
    const bool due = markedDue && AppSettings::instance().backupOnClose;
    if (markedDue && !AppSettings::instance().backupOnClose)
        backup::clearDue(proj->displayFile()); // the backup at closing is switched off: nothing is due
    if ((AppSettings::instance().backupOnOpen || due) && backupFolderReady(AskFolder::Once)) {
        // 0.65.0 (found while checking audit F03): the result is told; before, even a backup that failed was not
        QString out, err;
        QStringList notes;
        bool waits = false;
        backup::FullDrive full;
        bool unchanged = false;
        const bool ok = backup::backupProject(proj, AppSettings::instance().backupDir, AppSettings::instance().backupKeep, &out, &err,
                                              backup::Where::BackupFolder, &waits, &notes, nullptr, &full, &unchanged);
        if (markedDue && (ok || waits))
            backup::clearDue(proj->displayFile());
        if (full.full) { // 0.111.0: told once, not at every opening
            if (full.tell)
                QTimer::singleShot(0, this, [this, err] { tellBackupDriveFull(err); });
        } else if (!ok || !err.isEmpty())
            QTimer::singleShot(0, this, [this, ok, err] { tellBackupProblem(ok, err, tr("when the project opened")); });
        else if (due && !unchanged)
            showStatusNote(tr("The last session was ended before its backup could be made (a shutdown or a kill "
                                        "command); the backup was made now: %1")
                                         .arg(QFileInfo(out).fileName()),
                                     20000);
        if (!notes.isEmpty())
            QTimer::singleShot(0, this, [this, notes] { tellBackupCleanup(notes); });
        m_lastDueBackup = due && ok && !unchanged ? out : QString();
    }
    toolhost::host().notifyProjectChanged();
    // 0.111.0: here, for every way a project comes into the window (before, only openProject did it: Share This Project... and Put on the
    // Server... stayed off in a new project, the welcome project, an imported one and after Save As, until it was opened again)
    liveSyncAdopted();
    beginSeries(); // 0.116.0 (after Live Sync: it says whether this device may change the project)
    return true;
}

void MainWindow::tellBackupProblem(bool made, const QString &why, const QString &when)
{
    const QString msg = made ? tr("The automatic backup %1 is incomplete.\n\n%2").arg(when, why)
                             : tr("The automatic backup %1 failed.\n\n%2").arg(when, why);
    m_lastBackupProblem = msg;
    showStatusNote(made ? tr("The automatic backup is incomplete.") : tr("The automatic backup failed."), 15000);
    if (!QB_TEST_ENV_SET("QB_NO_DIALOGS"))
        QMessageBox::warning(this, tr("Backup"), msg);
}

// 0.111.0: the drive of the backups is nearly full (backup::FullDrive says when to tell it: once). The text names the folder and what
// to do. While writing goes on it is a notice beside the text that does not take the keyboard; at closing it waits for OK.
void MainWindow::tellBackupDriveFull(const QString &text, bool modal)
{
    m_lastBackupProblem = text;
    ++m_backupDriveFullTold;
    showStatusNote(tr("The drive for the backups is nearly full."), 15000);
    if (modal) {
        if (!QB_TEST_ENV_SET("QB_NO_DIALOGS"))
            QMessageBox::warning(this, tr("Backup"), text);
        return;
    }
    auto *box = new QMessageBox(QMessageBox::Warning, tr("Backup"), text, QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName(QStringLiteral("backupDriveFullNotice"));
    placeBesideText(box);
    showWithoutTakingKeys(box, box->button(QMessageBox::Ok));
    QTimer::singleShot(0, box, [this, box] { placeBesideText(box); });
}

void MainWindow::tellBackupCleanup(const QStringList &notes, bool modal)
{
    if (notes.isEmpty())
        return;
    const QString msg = tr("The backup was made, but %n older backup(s) could not be deleted and (stays|stay) in the backup folder. "
                           "Delete them by hand, or check who may delete there:\n\n%1", nullptr, int(notes.size()))
                            .arg(notes.join(QLatin1Char('\n')));
    m_lastBackupCleanupNote = msg;
    showStatusNote(tr("An older backup could not be deleted."), 15000);
    if (QB_TEST_ENV_SET("QB_NO_DIALOGS"))
        return;
    if (modal) { // at closing: nobody types any more
        QMessageBox::warning(this, tr("Backup"), msg);
        return;
    }
    // 0.93.0: while writing goes on (after a manual save, at opening), the notice never takes the keyboard
    auto *box = new QMessageBox(QMessageBox::Warning, tr("Backup"), msg, QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName(QStringLiteral("backupCleanupNotice"));
    placeBesideText(box);
    showWithoutTakingKeys(box, box->button(QMessageBox::Ok));
    QTimer::singleShot(0, box, [this, box] { placeBesideText(box); });
}

bool MainWindow::closeProject()
{
    if (!m_project)
        return true;
    // 0.111.0: a second one while this one waits (the service answers, a question is open) would take the project away under it
    if (m_closingProject)
        return false;
    const QScopedValueRollback<bool> closingNow(m_closingProject, true);
    // 0.109.0 (item 380): what the panes show is kept while they let go of it (a cancelled close keeps it going)
    m_uiReady = false;
    const auto closingEnds = qScopeGuard([this] { m_uiReady = m_project != nullptr; });
    if (!closeRevision()) // 0.116.0: (its pages are being made: a moment later)
        return false;
    if (m_composition)
        m_composition->close();
    // audio and video stop; where they were goes into the project's state
    for (MediaView *v : playback::hub().views())
        v->release();
    // item 170 (tool interface 1.5): the tools write their data of this project now (the sticky notes being typed)
    toolhost::host().notifyProjectClosing();
    saveUiState();
    // mind maps: saved, their windows closed, their boards let go (before the project goes)
    m_fixedMindMapId.clear();   // 0.92.0: kept in the project's view state (saveUiState above); the views let go
    m_inspector->setFixedMindMapId(QString());
    m_binder->setFixedMindMap(nullptr);
    m_inspector->mindMapPanel()->setItem(nullptr, QString());
    // 0.70.0 (audit A U-01): the boards are saved first and a failure counts like a failed save of texts (the
    // question below); they are closed only after it, and dropped only on "Close Without Saving"
    QString boardErr;
    const bool boardsSaved = mindmaps::saveAll(m_project.get(), &boardErr);
    bool discardBoards = false;
    ObjectsWindow::closeFor(m_project.get());
    // 0.116.0: the plot notes, dates, and corrections of the story window: what is being typed is kept and written now
    story::StoryWindow::closeFor(m_project.get());
    QString storyErr;
    const bool storySaved = !story::Board::existing(m_project.get()) || story::Board::existing(m_project.get())->flush(&storyErr);
    QString err;
    bool projectSaved = m_project->save(&err);
    if (!storySaved) {
        projectSaved = false;
        err = err.isEmpty() ? storyErr : err + QLatin1Char('\n') + storyErr;
    }
    if (!boardsSaved) {
        projectSaved = false;
        err = err.isEmpty() ? boardErr : err + QLatin1Char('\n') + boardErr;
    }
    // 0.111.0: a shared project is saved when its Live Sync service has the changes on the disk. A key that waited for its document's
    // lock may be typed meanwhile, and a commit of another device be taken in: that is saved, too.
    for (int round = 0; projectSaved && m_liveSync && round < 10; ++round) {
        projectSaved = m_liveSync->handOver(&err);
        if (!projectSaved || !m_project->hasUnsavedChanges())
            break;
        projectSaved = m_project->save(&err);
    }
    if (!projectSaved) {
        // 0.64.1: Scrivener has the .scriv open: the working copy holds the changes, the .scriv gets
        // them when it is opened here again after Scrivener closed it
        const bool scrivLock = !m_project->scrivenerLockRefused.isEmpty();
        if (scrivLock) {
            if (QMessageBox::warning(this, tr("Close Project"),
                                     tr("%1\n\nClose the project here anyway? The changes stay in this program's working "
                                        "copy. When you open the project here again after Scrivener has closed it, "
                                        "they go into the Scrivener project; where Scrivener changed something "
                                        "meanwhile, its version is read.")
                                         .arg(err),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                != QMessageBox::Yes)
                return false;
        } else {
            // 0.65.0 (audit F26): Keep Open is the default, and the texts can be saved elsewhere first
            QMessageBox box(QMessageBox::Warning, tr("Close Project"),
                            tr("The project could not be saved:\n%1\n\nKeep it open and try again after the cause is "
                               "fixed, save the texts that are not saved yet into another folder, or close and lose "
                               "the changes not saved.")
                                .arg(err),
                            QMessageBox::NoButton, this);
            box.setObjectName(QStringLiteral("closeUnsavedQuestion"));
            QPushButton *keep = box.addButton(tr("Keep Open"), QMessageBox::RejectRole);
            QPushButton *elsewhere = box.addButton(tr("Save Texts Elsewhere..."), QMessageBox::ActionRole);
            elsewhere->setObjectName(QStringLiteral("closeSaveElsewhere"));
            QPushButton *lose = box.addButton(tr("Close Without Saving"), QMessageBox::DestructiveRole);
            lose->setObjectName(QStringLiteral("closeLoseChanges"));
            box.setDefaultButton(keep);
            box.setEscapeButton(keep);
            box.exec();
            if (box.clickedButton() == elsewhere) {
                const QString parent = QFileDialog::getExistingDirectory(this, tr("Save the Texts Not Saved Into"),
                                                                         QDir::homePath());
                if (parent.isEmpty())
                    return false;
                tellEmergencyCopy(m_project->makeEmergencyCopy(parent), tr("Close Project"), tr("The project stays open."));
                return false;
            }
            if (box.clickedButton() != lose)
                return false;
            discardBoards = true;
        }
    }
    mindmaps::closeAll(m_project.get(), discardBoards);
    if (AppSettings::instance().backupOnClose && backupFolderReady(AskFolder::Once)) {
        QString out;
        QStringList notes;
        backup::FullDrive full;
        bool unchanged = false; // (0.114.0: none is made when nothing has changed since the last one)
        const bool ok = backup::backupProject(m_project.get(), AppSettings::instance().backupDir,
                                              AppSettings::instance().backupKeep, &out, &err, backup::Where::BackupFolder, nullptr, &notes,
                                              nullptr, &full, &unchanged);
        if (full.full) { // 0.111.0: told once, not at every closing
            if (full.tell)
                tellBackupDriveFull(err, true);
        } else if (!ok || !err.isEmpty()) // 0.65.0 (audit F03): an incomplete backup is told too
            tellBackupProblem(ok, err, tr("when the project closed"));
        tellBackupCleanup(notes, true);
    }
    std::unique_ptr<QObject> live = liveSyncDetach(); // 0.99.0 (Live Sync): what was captured is handed over, the locks are given up
    releaseLocks();
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *qr = qobject_cast<QuickRefWindow *>(w))
            qr->close();
    if (m_formatFind)
        m_formatFind->close();
    m_binder->setProject(nullptr);
    for (EditorPane *pane : m_panes)
        pane->setProject(nullptr);
    m_inspector->setProject(nullptr);
    setSplit(Qt::Vertical, false);
    palette::setProject(nullptr);
    look::activate(nullptr); // the areas show the look for new projects again
    settingslayer::activate(QString()); // the program's own settings again (0.62)
    clearBinderSteps();
    if (m_readAloud)
        m_readAloud->stopForClose();   // 0.100.0: closing the project ends a reading that this window started
    m_revisionList->setMarks(nullptr, nullptr); // 0.116.0
    m_inspector->setExtraTabVisible(QStringLiteral("revision"), false);
    m_project.reset();
    clearQuickFindings(true); // 0.109.2: the quick search's findings and arrows were of this project (its text stays)
    m_hostedOffline = false;
    clearStatusNote(); // 0.103.1 (item 227): the notes of the project (a copy's read-only note) go with it
    live.reset(); // (after the project, which points at its follower)
    crash::setSessionProject(QString());
    crash::note(QStringLiteral("project closed"));
    sysinfo::refresh(nullptr);
    refreshStyleUi();
    updateWindowTitle();
    updateTargetsDisplay();
    updateActions();
    rebuildLabelBar();
    toolhost::host().notifyProjectChanged();
    return true;
}

// 0.92.0: a note that asks for nothing (the update address could not be reached): a small text in the footer bar of
// the first editor (it was the status bar's left side before 0.93.0) that fades in and out twice and is gone.
void MainWindow::showFadingNote(const QString &text)
{
    if (m_panes[0])
        m_panes[0]->footerStatus()->showFading(text);
}

// ---------------------------------------------------------------- the fixed mind map (0.92.0)
// One item of the project can be fixed: the inspector's Mind Map tab then shows that item's board, whatever is
// selected in the binder or open in the editor. Kept per project and computer (the view state), released when the
// item goes into the Trash or is deleted. Only the tab is fixed: the other tabs follow the selected document, and a
// large window of a board does not switch.

void MainWindow::fixMindMap(BinderItem *item)
{
    if (!m_project || !item || item == m_project->trash() || m_project->isInTrash(item) || !m_project->item(item->id))
        return;
    m_fixedMindMapId = item->id;
    applyFixedMindMap();
    showStatusNote(tr("The Mind Map tab of the inspector now stays on \"%1\".").arg(item->title), 6000);
}

void MainWindow::releaseMindMap()
{
    if (m_fixedMindMapId.isEmpty())
        return;
    m_fixedMindMapId.clear();
    applyFixedMindMap();
    showStatusNote(tr("The Mind Map tab of the inspector follows the selected item again."), 6000);
}

void MainWindow::applyFixedMindMap()
{
    BinderItem *item = m_project && !m_fixedMindMapId.isEmpty() ? m_project->item(m_fixedMindMapId) : nullptr;
    if (item && (item == m_project->trash() || m_project->isInTrash(item)))
        item = nullptr;
    if (!item)
        m_fixedMindMapId.clear();
    m_binder->setFixedMindMap(item);
    m_inspector->setFixedMindMapId(m_fixedMindMapId);
    if (m_project && m_project->uiState.value(QStringLiteral("fixedMindMap")).toString() != m_fixedMindMapId) {
        m_project->uiState[QStringLiteral("fixedMindMap")] = m_fixedMindMapId;
        m_project->markUiStateDirty();
    }
    updateMindMapActions();
}

void MainWindow::updateMindMapActions()
{
    if (!a.contains(QStringLiteral("fixMindMap")))
        return;
    BinderItem *it = m_project ? m_inspector->item() : nullptr;
    const bool can = it && it != m_project->trash() && !m_project->isInTrash(it) && it->id != m_fixedMindMapId;
    a[QStringLiteral("fixMindMap")]->setEnabled(can);
    a[QStringLiteral("releaseMindMap")]->setEnabled(m_project && !m_fixedMindMapId.isEmpty());
}

// 0.109.0 (the audit of 2026-12-18, item 380): what the panes show goes with the next automatic save (this computer's file of the
// layout), so that after a crash the project opens at the document that was being written in, not at the one of the last close
void MainWindow::keepOpenDocuments()
{
    // (not while the project opens or closes: the panes take up and let go of their documents then, and the state stays as
    // restoreUiState() found it and saveUiState() kept it)
    if (!m_project || m_ending || !m_uiReady)
        return;
    QVariantMap &ui = m_project->uiState;
    ui[QStringLiteral("pane0")] = m_panes[0]->saveState();
    ui[QStringLiteral("split")] = isSplit();
    if (isSplit())
        ui[QStringLiteral("pane1")] = m_panes[1]->saveState();
    ui[QStringLiteral("activePane")] = m_active == m_panes[1] ? 1 : 0;
    m_project->markUiStateDirty();
}

void MainWindow::saveUiState()
{
    if (!m_project)
        return;
    QVariantMap &ui = m_project->uiState;
    ui[QStringLiteral("expanded")] = m_binder->expandedIds();
    QStringList sel;
    for (BinderItem *it : m_binder->selectedItems())
        sel << it->id;
    ui[QStringLiteral("binderSelection")] = sel;
    ui[QStringLiteral("pane0")] = m_panes[0]->saveState();
    ui[QStringLiteral("split")] = isSplit();
    ui[QStringLiteral("splitOrientation")] = int(m_editorSplit->orientation());
    if (isSplit())
        ui[QStringLiteral("pane1")] = m_panes[1]->saveState();
    ui[QStringLiteral("activePane")] = m_active == m_panes[1] ? 1 : 0;
    ui[QStringLiteral("collections")] = m_binder->collectionsVisible();
    ui[QStringLiteral("binderAffects")] = m_binderAffects;
    ui[QStringLiteral("fixedMindMap")] = m_fixedMindMapId;   // 0.92.0
    for (int i = 0; i < 2; ++i) {
        ui[QStringLiteral("corkMode%1").arg(i)] = m_panes[i]->corkMode();
        ui[QStringLiteral("affectsOther%1").arg(i)] = m_panes[i]->selectionAffectsOther();
        ui[QStringLiteral("affectsCopyholder%1").arg(i)] = m_panes[i]->selectionAffects() == EditorPane::AffectsCopyholder;
    }
    // the open Quick Reference panels come back with the project
    QVariantList panels;
    for (QuickRefWindow *qr : quickRefWindows())
        panels << qr->saveState();
    ui[QStringLiteral("quickRefs")] = panels;
    // where the writer was in the documents shown, and the inspector (0.21.1)
    for (QWidget *w : QApplication::allWidgets())
        if (auto *v = qobject_cast<TextColumnView *>(w); v && v->project() == m_project.get())
            v->rememberPlace();
        else if (auto *mv = qobject_cast<MediaView *>(w); mv && mv->project() == m_project.get())
            mv->rememberMediaPlace();
        else if (auto *bv = qobject_cast<MindMapView *>(w))
            bv->saveView();
    viewmem::setInspectorState(m_project.get(), m_inspector->saveState());
    // 0.64: only this computer's file of the layout; the project file is not touched by it
    m_project->markUiStateDirty();
}

void MainWindow::restoreUiState()
{
    const QVariantMap ui = m_project->uiState;
    m_binder->restoreExpanded(ui.value(QStringLiteral("expanded")).toStringList());
    const bool cols = ui.value(QStringLiteral("collections")).toBool();
    a[QStringLiteral("showCollections")]->setChecked(cols);
    m_binder->setCollectionsVisible(cols);
    QList<BinderItem *> sel;
    for (const QString &id : ui.value(QStringLiteral("binderSelection")).toStringList())
        if (BinderItem *it = m_project->item(id))
            sel << it;
    m_updatingUi = true;
    m_binder->select(sel, false);
    m_updatingUi = false;
    setBinderAffects(ui.value(QStringLiteral("binderAffects"), QStringLiteral("current")).toString());
    // 0.92.0: the fixed mind map of this project (not when its item is gone or in the Trash by now)
    m_fixedMindMapId = ui.value(QStringLiteral("fixedMindMap")).toString();
    applyFixedMindMap();
    for (int i = 0; i < 2; ++i) {
        m_panes[i]->setCorkMode(ui.value(QStringLiteral("corkMode%1").arg(i), 0).toInt());
        m_panes[i]->setSelectionAffectsOther(ui.value(QStringLiteral("affectsOther%1").arg(i), false).toBool());
    }
    if (ui.contains(QStringLiteral("pane0")))
        m_panes[0]->restoreState(ui.value(QStringLiteral("pane0")).toMap());
    else if (!sel.isEmpty())
        m_panes[0]->showItems(sel);
    else if (!m_project->draft()->children.isEmpty())
        m_panes[0]->showItems({m_project->draft()->children.first()});
    if (ui.value(QStringLiteral("split")).toBool()) {
        setSplit(Qt::Orientation(ui.value(QStringLiteral("splitOrientation"), int(Qt::Vertical)).toInt()), true);
        m_panes[1]->restoreState(ui.value(QStringLiteral("pane1")).toMap());
        if (ui.value(QStringLiteral("activePane")).toInt() == 1)
            setActivePane(m_panes[1]);
    }
    for (int i = 0; i < 2; ++i)
        if (ui.value(QStringLiteral("affectsCopyholder%1").arg(i)).toBool())
            m_panes[i]->setSelectionAffects(EditorPane::AffectsCopyholder);
    refreshInspector();
    // the inspector's tab, dividers, bookmark and object as they were (0.21.1)
    m_inspector->restoreState(viewmem::inspectorState(m_project.get()));
    if (AppSettings::instance().reopenQuickRefs) {
        for (const QVariant &v : ui.value(QStringLiteral("quickRefs")).toList()) {
            const QVariantMap st = v.toMap();
            if (BinderItem *it = m_project->item(st.value(QStringLiteral("item")).toString()))
                if (!m_project->isInTrash(it))
                    if (QuickRefWindow *qr = openQuickReference(it))
                        qr->restoreState(st);
        }
    }
    QTimer::singleShot(100, this, [this] {
        if (m_active) {
            activateWindow(); // (reopened panels must not keep the keyboard)
            m_active->focusEditor();
        }
    });
}

void MainWindow::showStartDialog(bool recentFirst, bool check)
{
    StartDialog dlg(this, recentFirst, check ? StartDialog::Mode::Check : StartDialog::Mode::Projects);
    if (dlg.exec() != QDialog::Accepted)
        return;
    switch (dlg.action()) {
    case StartDialog::Action::Create: {
        QString err;
        const QString scrivDir = QDir(dlg.location()).filePath(text::safeFileName(dlg.projectName()) + QLatin1String(".scriv"));
        if (dlg.scrivenerFormat() && QFileInfo::exists(scrivDir)) {
            QMessageBox::warning(this, tr("New Project"), tr("There is a file or folder with this name already:\n%1").arg(scrivDir));
            return;
        }
        const QString madeIn = dlg.scrivenerFormat() ? scrivener::workingCopiesDir() + QLatin1String("/.new-")
                                                           + QString::number(QCoreApplication::applicationPid())
                                                     : dlg.location();
        QDir().mkpath(madeIn);
        auto p = templates::createProject(dlg.selectedTemplate(), madeIn, dlg.projectName(), &err);
        if (!p) {
            QMessageBox::warning(this, tr("New Project"), err);
            return;
        }
        {
            // File > Options > Editing: formatting of new projects
            const AppSettings &as = AppSettings::instance();
            Formatting nf;
            nf.fontFamily = as.newFontFamily;
            nf.fontSize = as.newFontSize;
            nf.lineSpacing = as.newLineSpacing;
            nf.firstLineIndent = as.newFirstLineIndent;
            nf.paragraphSpacing = as.newParagraphSpacing;
            nf.align = as.newAlign;
            // styles: those of the template, else the ones saved for new projects
            nf.styles = p->formatting.styles;
            nf.script = p->formatting.script;
            StyleSheet saved;
            if (!nf.styles && styles::fromXmlString(as.newStylesXml, &saved))
                nf = styles::withSheet(nf, saved);
            p->formatting = nf;
            p->docs()->applyFormatting();
            // 0.112.0: the papers chosen in the window: the pages on the screen, compiled files, the printer
            if (const std::optional<ProjectPapers> papers = dlg.papers())
                papers->store(p.get());
            p->save();
        }
        if (dlg.scrivenerFormat()) {
            // made in a place of its own first, then written as .scriv
            const QString scrivDir = QDir(dlg.location()).filePath(text::safeFileName(dlg.projectName()) + QLatin1String(".scriv"));
            const QString tmpFolder = p->folderPath();
            auto wc = scrivener::convertToScrivener(p.get(), scrivDir, &err);
            p.reset();
            qb::pathsafety::removeTree(tmpFolder);
            qb::pathsafety::removeTree(madeIn);
            if (!wc) {
                QMessageBox::warning(this, tr("New Project"), err);
                return;
            }
            adoptProject(std::move(wc), true);
            break;
        }
        if (!ui::ownKeysForCopy(this, p, &err)) { // 0.113.0: from a template that was made of an encrypted project
            QMessageBox::warning(this, tr("New Project"), err);
            return;
        }
        adoptProject(std::move(p), true);
        break;
    }
    case StartDialog::Action::Open:
        openProject(dlg.openPath());
        break;
    case StartDialog::Action::Check:
        if (openProject(dlg.openPath()) && m_project)
            checkProject();
        break;
    case StartDialog::Action::ImportScrivener: {
        auto p = runScrivenerImport(this);
        if (p)
            adoptProject(std::move(p), true);
        break;
    }
    case StartDialog::Action::None: break;
    }
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!liveSyncConfirmClose()) { // 0.99.0 (Live Sync): closing the last window ends the hosting
        e->ignore();
        return;
    }
    if (!closeProject()) {
        e->ignore();
        return;
    }
    toolhost::host().shutdownTools(); // tools save their work (scratch pad notes)
    saveWindowSettings();
    profiles::saveActive(); // 0.95.0: the profile in use keeps what the program has now
    e->accept();
}

// 0.94.0 (item 89): the window's place, size and state are saved when they change, not only at the end (a crash
// lost them)
void MainWindow::windowPlaceChanged()
{
    if (m_windowPlaceTimer && isVisible())
        m_windowPlaceTimer->start();
}

void MainWindow::saveWindowPlace()
{
    if (!isVisible() || isMinimized() || isFullScreen())
        return;
    QSettings s;
    s.setValue(QStringLiteral("window/geometry"), saveGeometry());
    s.setValue(QStringLiteral("window/state"), saveState());
    s.sync();
}

void MainWindow::saveForTermination()
{
    // SIGTERM, SIGINT or SIGHUP (log out, shutdown, a kill command): everything saved
    // without questions; the program ends right after this (core/CrashGuard.cpp).
    if (m_project) {
        saveUiState();
        QString boardErr;
        const bool boardsSaved = mindmaps::saveAll(m_project.get(), &boardErr); // 0.70.0: checked
        QString err;
        bool projectSaved = m_project->save(&err);
        if (!boardsSaved) {
            projectSaved = false;
            err = err.isEmpty() ? boardErr : err + QLatin1Char('\n') + boardErr;
        }
        // 0.111.0: what a shared project saves is on the disk when its Live Sync service has it (that may be ending, too)
        if (projectSaved && m_liveSync)
            projectSaved = m_liveSync->handOver(&err, 4000);
        if (!projectSaved) {
            // 0.65.0 (audit F07): the texts not saved go into the emergency folder, the next start says where, and
            // the program ends with status 1 (before: a line on the error output only, and status 0)
            std::fprintf(stderr, "%s: saving before the end failed: %s\n", QB_APP_NAME, qPrintable(err));
            crash::setTerminationSaveFailed();
            const EmergencyReport rep = m_project->makeEmergencyCopy(QString());
            if (!rep.dir.isEmpty())
                std::fprintf(stderr, "%s: %d of %d files are in %s%s\n", QB_APP_NAME, rep.tally.written,
                             rep.tally.wanted, qPrintable(rep.dir), rep.complete() ? "" : " (INCOMPLETE)");
            // 0.99.0: in an encrypted project the notice (a plain file) names neither the title nor the error, which may
            // name documents
            writeEmergencyNotice(m_project->isEncrypted()
                                     ? tr("When the program was ended (by logging out, shutting down or a command), an "
                                          "encrypted project could not be saved. (Its name and the reason are left out of "
                                          "this note, because it is a plain file.)")
                                     : tr("When the program was ended (by logging out, shutting down or a command), the "
                                          "project \"%1\" could not be saved: %2")
                                           .arg(m_project->title(), err),
                                 rep);
        }
        // 0.81.0 (audit of 0.80.0, S-03): no time for the backup of the closing here; the next opening makes it
        if (projectSaved && AppSettings::instance().backupOnClose && backupFolderReady(AskFolder::Never, false))
            if (!backup::markDue(m_project->displayFile()))
                std::fprintf(stderr, "%s: the note of the backup due could not be written\n", QB_APP_NAME);
        releaseLocks();
    }
    toolhost::host().shutdownTools(); // the writing tools save their work (scratch pad notes)
    QLocalServer::removeServer(toolhost::host().linkPath());
    // Windows 0.106.0 (item 316, found by v019's Windows form): the link is a named pipe there and its marker file is what the
    // writing tools find; the end of a Windows session ends the process at once, so the marker goes here (it stayed behind)
    QFile::remove(toolhost::host().linkPath());
}

void MainWindow::writeEmergencyNotice(const QString &what, const EmergencyReport &rep)
{
    const QString folder = dataDir() + QStringLiteral("/Emergency");
    QDir().mkpath(folder);
    QString text = what;
    if (!rep.dir.isEmpty()) {
        if (rep.complete())
            text += QStringLiteral("\n\n") + tr("The texts and notes that were not saved are in (%1 of %1 files, with the "
                                                 "project file as it was in memory):\n%2")
                                                   .arg(rep.tally.wanted).arg(QDir::toNativeSeparators(rep.dir));
        else
            text += QStringLiteral("\n\n") + Project::emergencyText(rep);
    } else if (rep.nothingToWrite) {
        text += QStringLiteral("\n\n") + Project::emergencyText(rep);
    } else {
        text += QStringLiteral("\n\n") + tr("No copy of the texts could be written either.");
        if (!rep.reason.isEmpty() && rep.reason != tr("nothing to write"))
            text += QLatin1Char(' ') + rep.reason;
    }
    QFile f(folder + QStringLiteral("/notice.txt"));
    if (f.open(QIODevice::Append)) {
        f.write(text.toUtf8() + "\n\n");
        f.close();
    }
}

void MainWindow::showEmergencyNotice()
{
    const QString file = dataDir() + QStringLiteral("/Emergency/notice.txt");
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QString text = QString::fromUtf8(f.readAll()).trimmed();
    f.close();
    QFile::remove(file);
    if (text.isEmpty())
        return;
    m_lastEmergencyNotice = text;
    if (QB_TEST_ENV_SET("QB_NO_DIALOGS"))
        return;
    auto *box = new QMessageBox(QMessageBox::Warning, tr("Not Saved Last Time"), text, QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName(QStringLiteral("emergencyNotice"));
    box->open();
}

void MainWindow::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::ActivationChange && isActiveWindow() && m_project)
        if (series::Exchange *x = seriesui::exchangeOf(m_project.get())) // 0.116.0: another book may have been changed meanwhile
            x->soon();
    if (e->type() == QEvent::ActivationChange && !isActiveWindow() && m_project) {
        // switching to another program: a full save (the .scriv gets its search index and the
        // rest); a window of this program taking over (a dialog, a panel, the composition
        // window): the quick save of the autosave (0.60.5; the full one took a moment with a
        // large project in Scrivener format)
        // 0.64.2: a failure on the way to another program is told as for the autosave (it was passed over: on a
        // full disk the writer learned nothing, S-D06); not when a window of this program takes over (a question
        // of Close Project, a dialog): a second box on top of it; File > Save and closing try again and tell it
        QString err;
        const bool toOtherProgram = !QApplication::activeWindow();
        const bool ok = toOtherProgram ? m_project->save(&err) : m_project->autosave(&err);
        if (!ok && toOtherProgram)
            emit m_project->saveFailed(err);
    }
    if (e->type() == QEvent::WindowStateChange) {
        windowPlaceChanged();
        followFullScreen(); // 0.106.0 (item 258)
    }
    QMainWindow::changeEvent(e);
}

// Windows 0.106.0 (U-35): the full screen asked for at the start was lost on Windows before the window came up (a size or the
// maximized state given to the hidden window): asked again once the window shows, so it starts in full screen as it was left
void MainWindow::showEvent(QShowEvent *e)
{
    QMainWindow::showEvent(e);
    if (!m_fullScreenAtShow)
        return;
    m_fullScreenAtShow = false;
    QTimer::singleShot(0, this, [this] {
        if (isVisible() && !isMinimized() && !isFullScreen())
            setWindowState(windowState() | Qt::WindowFullScreen);
    });
}

// 0.106.0 (item 258): whatever brought the window into full screen or out of it (the command, Escape, the button's Leave Full
// Screen, a layout, the system): the menu bar and the button follow, and the next start knows it
void MainWindow::followFullScreen()
{
    const bool fs = isFullScreen();
    if (QAction *ac = a.value(QStringLiteral("fullScreen")); ac && ac->isChecked() != fs) {
        QSignalBlocker block(ac);
        ac->setChecked(fs);
    }
    if (fs && !m_fullScreenMenuHidden) {
        // (the small interface keeps the menu bar away itself: what counts there is whether the full interface showed it)
        m_menuBarBeforeFullScreen = m_small ? m_smallMenuBarShown : !menuBar()->isHidden();
        m_fullScreenMenuHidden = true;
        menuBar()->hide();
    } else if (!fs && m_fullScreenMenuHidden) {
        m_fullScreenMenuHidden = false;
        if (m_small)
            m_smallMenuBarShown = m_menuBarBeforeFullScreen; // (the small interface gives it back when it ends)
        else
            menuBar()->setVisible(m_menuBarBeforeFullScreen);
    }
    if (m_fullScreenButton) {
        m_fullScreenButton->setVisible(fs && !m_small); // (the small interface has its own Menu button)
        placeFullScreenButton();
    }
    // (Windows 0.106.0: not while the window is being hidden, when it is closed: Windows can report the end of full screen then,
    // and the next start was not in full screen; isHidden() is already true at that moment, isVisible() not yet)
    if (isVisible() && !isHidden()) {
        QSettings st;
        st.setValue(QStringLiteral("window/fullScreen"), fs);
        st.setValue(QStringLiteral("window/maximizedBeforeFullScreen"), m_maximizedBeforeFullScreen);
    }
}

void MainWindow::placeFullScreenButton()
{
    if (!m_fullScreenButton || m_fullScreenButton->isHidden())
        return;
    // at the bottom left, just above the bottom line (whose left end shows Live Sync's status)
    int line = 28;
    if (QWidget *foot = findChild<QWidget *>(QStringLiteral("binderFoot")); foot && foot->isVisible())
        line = foot->height();
    const QSize sz = m_fullScreenButton->sizeHint();
    m_fullScreenButton->setGeometry(2, qMax(0, height() - line - sz.height() - 2), sz.width(), sz.height());
    m_fullScreenButton->raise();
}

void MainWindow::leaveFullScreen()
{
    if (!isFullScreen())
        return;
    if (m_maximizedBeforeFullScreen)
        showMaximized();
    else
        showNormal();
}

void MainWindow::keyPressEvent(QKeyEvent *e)
{
    // 0.106.0 (item 258): Escape that nothing else took (an open menu, popup or window, a field one types into and
    // Composition Mode have it first) leaves full screen
    if (e->key() == Qt::Key_Escape && e->modifiers() == Qt::NoModifier && isFullScreen()
        && !qobject_cast<QLineEdit *>(QApplication::focusWidget()) && !qobject_cast<QAbstractSpinBox *>(QApplication::focusWidget())) {
        leaveFullScreen();
        e->accept();
        return;
    }
    QMainWindow::keyPressEvent(e);
}

void MainWindow::moveEvent(QMoveEvent *e)
{
    QMainWindow::moveEvent(e);
    windowPlaceChanged();
}

// ------------------------------------------------------------------ item operations

QList<BinderItem *> MainWindow::actionItems() const
{
    if (!m_project)
        return {};
    QWidget *fw = QApplication::focusWidget();
    if (m_active && (m_active->mode() == ViewMode::Corkboard || m_active->mode() == ViewMode::Outliner)
        && fw && m_active->isAncestorOf(fw)) {
        const auto sel = m_active->selectedItems();
        if (!sel.isEmpty())
            return sel;
    }
    if (fw && m_active && m_active->hasCopyholder() && m_active->copyholder()->isAncestorOf(fw))
        return {m_active->copyholderItem()}; // the keyboard is in the copyholder: its document
    if (fw && m_active && m_active->isAncestorOf(fw)) {
        if (BinderItem *it = m_active->currentItem())
            return {it};
    }
    const auto sel = m_binder->selectedItems();
    if (!sel.isEmpty())
        return sel;
    if (m_active && m_active->currentItem())
        return {m_active->currentItem()};
    return {};
}

BinderItem *MainWindow::insertionPoint(int *row) const
{
    *row = -1;
    QList<BinderItem *> sel = actionItems();
    // inside a corkboard/outliner: add to the shown container
    QWidget *fw = QApplication::focusWidget();
    if (m_active && (m_active->mode() == ViewMode::Corkboard || m_active->mode() == ViewMode::Outliner) && fw
        && m_active->isAncestorOf(fw)) {
        const auto cards = m_active->selectedItems();
        if (!cards.isEmpty()) {
            *row = cards.last()->row() + 1;
            return cards.last()->parent;
        }
        if (m_active->items().size() == 1)
            return m_active->items().first();
    }
    BinderItem *target = sel.isEmpty() ? nullptr : sel.last();
    if (!target)
        return m_project->draft();
    if (m_project->isInTrash(target))
        return m_project->draft();
    if (target->isFolder())
        return target;
    *row = target->row() + 1;
    return target->parent;
}

BinderItem *MainWindow::newItem(ItemType type, const QString &templateId)
{
    int row = -1;
    BinderItem *parent = insertionPoint(&row);
    QString tmpl = templateId;
    if (tmpl.isEmpty() && type == ItemType::Text)
        tmpl = parent->defaultTemplate;
    BinderItem *tpl = tmpl.isEmpty() ? nullptr : m_project->item(tmpl);
    const QString title = type == ItemType::Folder ? tr("New Folder") : (tpl ? tpl->title : tr("Untitled"));
    BinderItem *it = m_project->model()->createItem(parent, row, type, title);
    pushMadeStep(type == ItemType::Folder ? tr("New Folder") : tr("New Text"), {it}); // 0.109.0 (item 376)
    if (tpl) {
        m_project->docs()->setContent(it->id, m_project->docs()->text(tpl->id));
        it->synopsis = tpl->synopsis;
        it->icon = tpl->icon;
        it->label = tpl->label;
        it->status = tpl->status;
        it->keywords = tpl->keywords;
        it->custom = tpl->custom;
        if (tpl->scriptMode) // (an empty script sheet: the first paragraph gets the first element)
            m_project->setScriptMode(it, true);
    } else if (type == ItemType::Text) {
        // among scripts a new document is a script as well
        int texts = 0, scripts = 0;
        for (BinderItem *c : parent->children)
            if (c != it && c->type == ItemType::Text) {
                ++texts;
                scripts += c->scriptMode;
            }
        if (texts > 0 && scripts == texts)
            m_project->setScriptMode(it, true);
    }
    // show it and let the user type the title (the small interface keeps the text in sight: no binder panel for it)
    if (!m_small)
        m_binder->show();
    m_updatingUi = true;
    m_binder->select({it}, false);
    m_updatingUi = false;
    if (!m_active->isLocked()) {
        if (m_active->mode() == ViewMode::Corkboard || m_active->mode() == ViewMode::Outliner) {
            m_active->refresh();
            if (m_active->mode() == ViewMode::Corkboard) {
                m_active->corkboard()->rebuild();
                m_active->corkboard()->selectItems({it});
                m_active->corkboard()->editTitleOf(it);
                return it;
            }
        } else {
            loadInPane(m_active, {it});
        }
    }
    m_binder->editTitle(it);
    return it;
}

void MainWindow::moveSelection(int dx, int dy)
{
    if (!m_project)
        return;
    QList<BinderItem *> items = BinderModel::topLevelOnly(actionItems());
    if (items.isEmpty())
        return;
    BinderModel *m = m_project->model();
    BinderItem *first = items.first();
    BinderItem *parent = first->parent;
    for (BinderItem *it : items)
        if (it->parent != parent || it->isRootFolder())
            return;
    const QList<Place> before = placesOf(items); // 0.109.0 (item 376)
    if (dy < 0) {
        const int r = first->row();
        if (r > 0)
            m->moveItems(items, parent, r - 1);
    } else if (dy > 0) {
        const int r = items.last()->row();
        if (r + 1 < parent->children.size())
            m->moveItems(items, parent, r + 2);
    } else if (dx < 0) {
        if (parent->parent)
            m->moveItems(items, parent->parent, parent->row() + 1);
    } else if (dx > 0) {
        const int r = first->row();
        if (r > 0) {
            BinderItem *target = parent->children.at(r - 1);
            m->moveItems(items, target, target->children.size());
            m_binder->tree()->expand(m->indexFor(target));
        }
    }
    pushMoveStep(tr("Move"), before, items);
    m_updatingUi = true;
    m_binder->select(items, false);
    m_updatingUi = false;
}

void MainWindow::duplicateItems()
{
    if (!m_project)
        return;
    QList<BinderItem *> created;
    QString copyError; // 0.65.0 (audit F06): the first copy that failed
    std::function<BinderItem *(BinderItem *, BinderItem *, int, bool)> dup = [&](BinderItem *src, BinderItem *parent, int row,
                                                                                 bool top) -> BinderItem * {
        BinderItem *it = m_project->model()->createItem(parent, row, src->type, top ? src->title + tr(" (copy)") : src->title);
        it->synopsis = src->synopsis;
        it->label = src->label;
        it->status = src->status;
        it->keywords = src->keywords;
        it->custom = src->custom;
        it->icon = src->icon;
        it->scriptMode = src->scriptMode;
        it->fileExt = src->fileExt;
        it->sourceUrl = src->sourceUrl;
        it->includeInCompile = src->includeInCompile;
        it->sectionType = src->sectionType;
        it->target = src->target;
        it->targetChars = src->targetChars;
        QString why;
        if (copyError.isEmpty() && !m_project->docs()->copyDocument(src->id, it->id, &why))
            copyError = tr("%1: %2").arg(src->title, why);
        it->wordCount = src->wordCount;
        it->charCount = src->charCount;
        for (BinderItem *c : src->children)
            if (copyError.isEmpty())
                dup(c, it, -1, false);
        return it;
    };
    for (BinderItem *src : BinderModel::topLevelOnly(actionItems())) {
        if (src->isRootFolder() || !copyError.isEmpty())
            continue;
        created << dup(src, src->parent, src->row() + 1, true);
    }
    if (!copyError.isEmpty()) {
        // 0.65.0 (audit F06): a duplicate that is not complete is taken out again, so it is never taken for a copy
        for (BinderItem *it : std::as_const(created))
            m_project->model()->deletePermanently(it);
        m_project->markIndexDirty();
        const QString msg = tr("The duplicate could not be made, so nothing was added:\n%1").arg(copyError);
        if (QB_TEST_ENV_SET("QB_NO_DIALOGS"))
            showStatusNote(msg, 10000);
        else
            QMessageBox::warning(this, tr("Duplicate"), msg);
        return;
    }
    m_project->markIndexDirty();
    pushMadeStep(tr("Duplicate"), created); // 0.109.0 (item 376)
    m_binder->select(created, true);
}

void MainWindow::splitDocument(bool selectionAsTitle)
{
    TextEditor *e = m_active->currentEditor();
    if (!e || !e->item() || !m_project || e->isNotes())
        return;
    BinderItem *item = e->item();
    QTextCursor c = e->textCursor();
    QString title = tr("Untitled");
    int pos = c.position();
    if (selectionAsTitle) {
        if (!c.hasSelection()) {
            QMessageBox::information(this, tr("Split"), tr("Select the text to use as the title of the new document."));
            return;
        }
        title = c.selectedText().simplified().left(120);
        pos = c.selectionStart();
    }
    QTextDocument *doc = e->document();
    // 0.81.1 (audit of 0.81.0, F-01): not a text whose file cannot be read (shown read-only, never written): the part
    // split off would have stayed in the shown text too, and the change to it in memory only
    if (const QString why = m_project->docs()->whyNotEditable(item->id); !why.isEmpty()) {
        const QString msg = tr("\"%1\" cannot be split: %2, and such a file is never written over. Repair it first (Roll "
                               "Back to a snapshot in the inspector, or repair the file in the program that wrote it).")
                                .arg(item->title, why);
        if (QB_TEST_ENV_SET("QB_NO_DIALOGS"))
            showStatusNote(msg, 10000);
        else
            QMessageBox::information(this, tr("Split"), msg);
        return;
    }
    // 0.64.1: not inside a table or a figure. Qt widens a selection that leaves a frame to the whole
    // frame, so the split lost the table (or the figure) from both documents.
    {
        QTextCursor at(doc);
        at.setPosition(pos);
        if (at.currentFrame() != doc->rootFrame()) {
            const QString why = tr("A document cannot be split inside a table or a picture's caption. Put the cursor "
                                   "before or after the table or the picture, then split again.");
            if (QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                showStatusNote(why, 10000);
            else
                QMessageBox::information(this, tr("Split"), why);
            return;
        }
    }
    // the frame (table, figure) a position is in; the root frame for the main text
    auto frameAt = [](QTextDocument *d, int p) {
        QTextCursor fc(d);
        fc.setPosition(qBound(0, p, d->characterCount() - 1));
        return fc.currentFrame();
    };
    QTextCursor rest(doc);
    rest.setPosition(pos);
    rest.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    const QTextDocumentFragment frag = rest.selection();
    QTextDocument part;
    display::prepareDocument(&part, m_project->formatting, 1.0);
    part.setBaseUrl(doc->baseUrl()); // 0.70.0 (audit A U-03): its pictures are found in the source's folder
    QTextCursor pc(&part);
    pc.insertFragment(frag);
    DocumentStore::carryPictures(&part, doc, &part);
    {
        // a fragment does not bring the paragraph format (style, script element) of its first paragraph along
        const QTextBlock from = doc->findBlock(pos);
        QTextCursor fc(part.begin());
        fc.setBlockFormat(from.blockFormat());
        fc.setBlockCharFormat(from.charFormat());
    }
    // drop a leading empty paragraph, unless a table or a figure follows it (Qt keeps an empty
    // paragraph before every frame, and the selection would take the whole frame along)
    if (part.blockCount() > 1 && part.begin().text().isEmpty() && frameAt(&part, part.begin().next().position()) == part.rootFrame()) {
        QTextCursor del(&part);
        del.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
        del.removeSelectedText();
    }
    // 0.109.0 (item 376): the text before the split, for Undo
    std::shared_ptr<QTextDocument> beforeSplit(doc->clone());
    rest.beginEditBlock();
    // split at the start of a paragraph: the paragraph break before it goes as well,
    // so that no empty paragraph stays behind
    // (not when a table or a figure ends right before it: the selection would take it along)
    if (pos > 0 && doc->findBlock(pos).position() == pos && frameAt(doc, pos - 1) == doc->rootFrame()) {
        rest.setPosition(pos - 1);
        rest.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    }
    rest.removeSelectedText();
    rest.endEditBlock();
    BinderItem *it = m_project->model()->createItem(item->parent, item->row() + 1, ItemType::Text, title);
    m_project->docs()->setContent(it->id, &part);
    it->label = item->label;
    it->status = item->status;
    it->scriptMode = item->scriptMode;
    m_project->docs()->recount(item->id);
    {
        // 0.109.0 (item 376): Undo takes the new document into the Trash and gives the first its whole text back; Redo splits again
        std::shared_ptr<QTextDocument> afterSplit(doc->clone());
        const QString source = item->id;
        auto textBack = [this, source](const std::shared_ptr<QTextDocument> &text) {
            if (!m_project || !m_project->item(source))
                return;
            m_project->docs()->setContent(source, text.get());
            m_project->docs()->recount(source);
        };
        pushMadeStep(tr("Split"), {it}, [textBack, beforeSplit] { textBack(beforeSplit); },
                     [textBack, afterSplit] { textBack(afterSplit); });
    }
    if (m_active->mode() == ViewMode::Single)
        loadInPane(m_active, {it});
    m_updatingUi = true;
    m_binder->select({it}, false);
    m_updatingUi = false;
}

void MainWindow::mergeDocuments()
{
    if (!m_project)
        return;
    QList<BinderItem *> items;
    for (BinderItem *it : actionItems())
        if (it->hasText() && !it->isRootFolder())
            items << it;
    if (items.size() < 2)
        return;
    std::sort(items.begin(), items.end(), [](BinderItem *a, BinderItem *b) {
        QList<int> pa, pb;
        for (BinderItem *x = a; x->parent; x = x->parent)
            pa.prepend(x->row());
        for (BinderItem *x = b; x->parent; x = x->parent)
            pb.prepend(x->row());
        return pa < pb;
    });
    // 0.81.1 (audit of 0.81.0, F-01): not with a document whose text or notes cannot be read. Its file is never written,
    // so the merged text would have existed only in memory while the others went to the Trash.
    {
        QStringList blocked;
        for (BinderItem *it : std::as_const(items)) {
            m_project->docs()->text(it->id);
            m_project->docs()->notes(it->id);
            const QString why = m_project->docs()->whyNotEditable(it->id);
            const QString whyNotes = m_project->docs()->whyNotEditable(it->id, true);
            if (!why.isEmpty())
                blocked << tr("\"%1\": %2").arg(it->title, why);
            else if (!whyNotes.isEmpty())
                blocked << tr("\"%1\" (notes): %2").arg(it->title, whyNotes);
        }
        if (!blocked.isEmpty()) {
            const QString msg = tr("The documents were not merged. These cannot be changed, and their files are never "
                                   "written over:\n%1\n\nRepair them first (Roll Back to a snapshot in the inspector, or "
                                   "repair the file in the program that wrote it and open the project again), then merge.")
                                    .arg(blocked.join(QLatin1Char('\n')));
            if (QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                showStatusNote(msg, 15000);
            else
                QMessageBox::information(this, tr("Merge Documents"), msg);
            return;
        }
    }
    if (ask::question(this, tr("Merge Documents"),
                              tr("Merge %1 documents into \"%2\"? The others are moved to the Trash.")
                                  .arg(items.size())
                                  .arg(items.first()->title), QMessageBox::Yes | QMessageBox::No, QMessageBox::No, tr("Merge"))
        != QMessageBox::Yes)
        return;
    BinderItem *target = items.first();
    QTextDocument *doc = m_project->docs()->text(target->id);
    QTextCursor c(doc);
    c.beginEditBlock();
    const AppSettings &as = AppSettings::instance();
    for (int i = 1; i < items.size(); ++i) {
        c.movePosition(QTextCursor::End);
        // File > Options > General > Separators (0.21)
        display::insertSeparator(c, as.sepMerge, as.sepMergeCustom, m_project->formatting);
        // 0.70.0 (audit A U-03): the pictures go along (into the target's folder at its next save)
        DocumentStore::carryPictures(m_project->docs()->text(items[i]->id), m_project->docs()->text(items[i]->id), doc);
        c.insertFragment(QTextDocumentFragment(m_project->docs()->text(items[i]->id)));
        if (!items[i]->synopsis.isEmpty())
            target->synopsis += (target->synopsis.isEmpty() ? QString() : QStringLiteral("\n")) + items[i]->synopsis;
        for (const QString &k : items[i]->keywords)
            if (!target->keywords.contains(k))
                target->keywords << k;
        // 0.64.1 (the writer's choice, 2026-11-09): the notes are merged as well, with the same separator
        if (!m_project->docs()->notesPlainText(items[i]->id).trimmed().isEmpty()) {
            QTextDocument *targetNotes = m_project->docs()->notes(target->id);
            QTextCursor nc(targetNotes);
            nc.beginEditBlock();
            nc.movePosition(QTextCursor::End);
            if (!targetNotes->toPlainText().trimmed().isEmpty()) {
                display::insertSeparator(nc, as.sepMerge, as.sepMergeCustom, m_project->formatting);
                if (as.sepMerge == QLatin1String("none"))
                    nc.insertBlock(display::normalBlockFormat(m_project->formatting)); // notes always start a paragraph
            }
            DocumentStore::carryPictures(m_project->docs()->notes(items[i]->id), m_project->docs()->notes(items[i]->id), targetNotes);
            nc.insertFragment(QTextDocumentFragment(m_project->docs()->notes(items[i]->id)));
            nc.endEditBlock();
        }
    }
    c.endEditBlock();
    m_project->notifyItemChanged(target, true);
    m_project->model()->moveToTrash(items.mid(1));
    loadInPane(m_active, {target});
    m_binder->select({target}, false);
}

void MainWindow::setIconFor(const QString &icon)
{
    if (!m_project)
        return;
    for (BinderItem *it : actionItems()) {
        it->icon = icon;
        m_project->notifyItemChanged(it, false);
    }
    m_project->markIndexDirty();
    icons::clearCache();
    rememberIcon(icon);
}

void MainWindow::openLink(EditorPane *from, const QString &href)
{
    // an object (0.20): shown in the Objects tab of the inspector
    if (!objects::idFromLink(href).isEmpty()) {
        const QString id = objects::idFromLink(href);
        if (!m_project || !m_project->objects()->object(id)) {
            QMessageBox::information(this, tr("Object Link"), tr("The linked object no longer exists."));
            return;
        }
        showObject(id);
        return;
    }
    if (href.startsWith(QLatin1String("qb://"))) {
        BinderItem *it = m_project ? m_project->item(href.mid(5)) : nullptr;
        if (!it) {
            QMessageBox::information(this, tr("Document Link"), tr("The linked document no longer exists."));
            return;
        }
        const QString mode = AppSettings::instance().linkOpens;
        if (mode == QLatin1String("window"))
            openQuickReference(it);
        else if (mode == QLatin1String("current") || !from)
            (from ? from : m_active)->showItems({it});
        else if (mode == QLatin1String("copyholder"))
            from->openCopyholder(it);
        else {
            if (!isSplit())
                setSplit(Qt::Vertical, true);
            otherPane(from)->showItems({it});
        }
        return;
    }
    links::open(this, href); // 0.64.1: web and mail at once, other targets asked, programs never
}

void MainWindow::showObject(const QString &objectId)
{
    if (!m_project || !m_project->objects()->object(objectId))
        return;
    a[QStringLiteral("showInspector")]->setChecked(true);
    m_inspector->showTab(Inspector::Objects);
    m_inspector->objectsPanel()->showObject(objectId);
}

QuickRefWindow *MainWindow::openQuickReference(BinderItem *item)
{
    if (!m_project || !item)
        return nullptr;
    auto *w = new QuickRefWindow(m_project.get(), item, this);
    if (AppSettings::instance().floatQuickRef)
        w->setFloating(true);
    connect(w, &QuickRefWindow::revealRequested, this, [this](BinderItem *it) {
        if (!it || !m_project)
            return;
        if (!m_binder->isVisible())
            a[QStringLiteral("showBinder")]->trigger();
        m_updatingUi = true;
        m_binder->reveal(it);
        m_updatingUi = false;
        raise();
        activateWindow();
    });
    connect(w, &QuickRefWindow::openInEditorRequested, this, [this](BinderItem *it) {
        if (!it)
            return;
        loadInPane(m_active, {it});
        raise();
        activateWindow();
    });
    // a document link in a panel: where the options say, but never by replacing the panel's own text
    connect(w, &QuickRefWindow::linkActivated, this, [this](const QString &href) {
        if (!href.startsWith(QLatin1String("qb://"))) {
            openLink(nullptr, href);
            return;
        }
        BinderItem *it = m_project ? m_project->item(href.mid(5)) : nullptr;
        if (!it)
            return;
        if (AppSettings::instance().linkOpens == QLatin1String("window"))
            openQuickReference(it);
        else
            loadInPane(m_active, {it});
    });
    shareShortcuts(w);
    w->show();
    return w;
}

QList<QuickRefWindow *> MainWindow::quickRefWindows() const
{
    QList<QuickRefWindow *> out;
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *qr = qobject_cast<QuickRefWindow *>(w))
            if (qr->parentWidget() == this && !qr->testAttribute(Qt::WA_WState_Hidden))
                out << qr;
    return out;
}

void MainWindow::shareShortcuts(QWidget *window)
{
    // A shortcut works in the window its command belongs to. The commands that
    // act on "the text with the cursor" (editor() looks at the keyboard focus)
    // are useful in Quick Reference panels and composition mode as well.
    for (const commands::Command &c : commands::all()) {
        if (!c.action)
            continue;
        const bool text = c.category == tr("Format") || c.category == tr("Insert") || c.key.startsWith(QLatin1String("style:")) || c.key.startsWith(QLatin1String("script:"))
                          || c.key == QLatin1String("save")
                          || c.key.startsWith(QLatin1String("media")); // play and pause while typing anywhere
        if (text && !window->actions().contains(c.action))
            window->addAction(c.action);
    }
}

void MainWindow::addToProjectBookmarks(const QList<BinderItem *> &items)
{
    if (!m_project)
        return;
    bool any = false;
    for (BinderItem *it : items) {
        const QString target = QStringLiteral("qb://") + it->id;
        bool exists = false;
        for (const Bookmark &b : m_project->projectBookmarks)
            exists = exists || b.target == target;
        if (!exists) {
            m_project->projectBookmarks.append({it->title, target});
            any = true;
        }
    }
    if (!any)
        return;
    m_project->notifyBookmarksChanged();
    // show where it went: the project's section of Inspector ▸ Bookmarks
    if (m_inspector->isVisible()) {
        m_inspector->showTab(Inspector::Bookmarks);
        if (QListWidget *list = m_inspector->projectBookmarkList(); list && list->count() > 0) {
            list->setCurrentRow(list->count() - 1);
            list->scrollToItem(list->currentItem());
        }
    }
}

void MainWindow::fillItemMenu(QMenu *menu)
{
    menu->addAction(a[QStringLiteral("newText")]);
    menu->addAction(a[QStringLiteral("newFolder")]);
    menu->addMenu(m_templateMenu);
    menu->addSeparator();
    menu->addAction(a[QStringLiteral("openOther")]);
    menu->addAction(a[QStringLiteral("openCopyholder")]);
    menu->addAction(a[QStringLiteral("quickRef")]);
    menu->addSeparator();
    menu->addAction(a[QStringLiteral("rename")]);
    menu->addAction(a[QStringLiteral("duplicate")]);
    menu->addAction(a[QStringLiteral("group")]);
    menu->addAction(a[QStringLiteral("trash")]);
    menu->addSeparator();
    // 0.99.0: a right-click menu shows only what can act (the Documents menu keeps them, grayed)
    for (const char *k : {"toFolder", "toText", "sheetToObject"})
        if (a[QLatin1String(k)]->isEnabled())
            menu->addAction(a[QLatin1String(k)]);
    menu->addMenu(m_labelMenu);
    menu->addMenu(m_statusMenu);
    menu->addAction(a[QStringLiteral("includeCompile")]);
    menu->addMenu(m_iconMenu);
    menu->addMenu(m_defaultTemplateMenu);
    menu->addSeparator();
    menu->addAction(a[QStringLiteral("bookmark")]);
    if (m_project && !m_project->collections.isEmpty()) {
        QMenu *cm = menu->addMenu(tr("Add to Collection"));
        for (const Collection &c : m_project->collections) {
            if (c.isSearch)
                continue;
            const QString id = c.id;
            cm->addAction(c.name, this, [this, id] { m_binder->addToCollection(id, actionItems()); });
        }
    }
    menu->addAction(a[QStringLiteral("snapshot")]);
    if (a[QStringLiteral("merge")]->isEnabled())
        menu->addAction(a[QStringLiteral("merge")]);
    menu->addAction(a[QStringLiteral("exportFiles")]);
    if (m_project) {
        const auto items = actionItems();
        if (items.size() == 1 && items.first() == m_project->trash())
            menu->addAction(a[QStringLiteral("emptyTrash")]);
    }
}

void MainWindow::showItemContextMenu(const QPoint &globalPos, int lookPart)
{
    updateActions();
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("itemContextMenu"));
    fillItemMenu(&menu);
    if (m_binder->showsArbitraryCollection() && m_binder->resultsList()->hasFocus()) {
        menu.addSeparator();
        menu.addAction(tr("Remove From Collection"), this,
                       [this] { m_binder->removeFromCollection(m_binder->selectedItems()); });
    }
    // Android 0.92.0: on a tablet the binder row's menu also fixes or releases the mind map (the pin shows only on the
    // selected row there)
    if (windowcare::tabletMode() && lookPart == int(lookmenu::Part::Binder) && a.contains(QStringLiteral("fixMindMap"))) {
        updateMindMapActions();
        menu.addSeparator();
        menu.addAction(a[QStringLiteral("fixMindMap")]);
        menu.addAction(a[QStringLiteral("releaseMindMap")]);
    }
    // the colors and fonts of the binder, corkboard or outliner (0.40.2)
    if (lookPart >= 0)
        lookmenu::add(&menu, lookmenu::Part(lookPart), this);
    menu.exec(globalPos);
}

// 0.90.1 (the usability review of 0.90.0, UR-14): a right-click on the binder's empty space offered every command of
// the selected document (Rename, Move to Trash, Merge ...), which act on a document the writer may not have in mind
// after clicking below the list; now only what makes something new, and the binder's look
void MainWindow::showBinderBackgroundMenu(const QPoint &globalPos)
{
    updateActions();
    QMenu menu(this);
    menu.setObjectName(QStringLiteral("binderBackgroundMenu"));
    menu.addAction(a[QStringLiteral("newText")]);
    menu.addAction(a[QStringLiteral("newFolder")]);
    menu.addMenu(m_templateMenu);
    lookmenu::add(&menu, lookmenu::Part::Binder, this);
    menu.exec(globalPos);
}

void MainWindow::showHeaderMenu(EditorPane *pane, const QPoint &globalPos)
{
    setActivePane(pane);
    QMenu menu(this);
    QAction *lock = menu.addAction(tr("Lock in Place"));
    lock->setCheckable(true);
    lock->setChecked(pane->isLocked());
    connect(lock, &QAction::toggled, pane, &EditorPane::setLocked);
    menu.addAction(a[QStringLiteral("reveal")]);
    menu.addAction(a[QStringLiteral("quickRef")]);
    menu.addAction(a[QStringLiteral("openOther")]);
    if (pane->hasCopyholder())
        menu.addAction(a[QStringLiteral("closeCopyholder")]);
    menu.addSeparator();
    menu.addAction(a[QStringLiteral("snapshot")]);
    menu.addAction(a[QStringLiteral("bookmark")]);
    menu.addMenu(m_labelMenu);
    menu.addMenu(m_statusMenu);
    menu.addMenu(m_iconMenu);
    lookmenu::add(&menu, lookmenu::Part::HeaderBar, this); // the header bar's colors and font (0.40.2)
    menu.setObjectName(QStringLiteral("headerContextMenu"));
    menu.exec(globalPos);
    updateActions();
}

void MainWindow::showPageSetup()
{
    if (!m_project)
        return;
    if (PapersDialog::edit(m_project.get(), this))
        updateViewButtons();
}

void MainWindow::enterComposition()
{
    if (!m_project || m_composition)
        return;
    QList<BinderItem *> items = m_active->items();
    const bool scriv = m_active->mode() == ViewMode::Combined;
    if (items.isEmpty() || (m_active->mode() != ViewMode::Single && !scriv)) {
        BinderItem *it = m_active->currentItem();
        if (!it || !it->hasText())
            return;
        items = {it};
    }
    TextEditor *e = m_active->currentEditor();
    // File > Options > Behaviors > Composition Mode: the main window out of the way (0.21; minimized,
    // not hidden, so that the program does not end when composition mode is closed)
    const bool hideMain = AppSettings::instance().compositionHideMain && !isMinimized();
    const bool wasMaximized = isMaximized();
    m_composition = new CompositionWindow(m_project.get(), items, scriv, e ? e->item() : nullptr,
                                          e ? e->textCursor().position() : 0);
    if (hideMain)
        showMinimized();
    connect(m_composition, &CompositionWindow::closed, this, [this, hideMain, wasMaximized](BinderItem *it, int pos) {
        if (hideMain)
            wasMaximized ? showMaximized() : showNormal();
        activateWindow();
        if (!it)
            return;
        for (TextEditor *ed : m_active->textView()->editors()) {
            if (ed->item() == it) {
                ed->setFocus();
                QTextCursor c = ed->textCursor();
                c.setPosition(qBound(0, pos, ed->document()->characterCount() - 1));
                ed->setTextCursor(c);
                m_active->textView()->ensureCursorVisible(ed);
            }
        }
    });
    // Moving on to another document (Alt+Shift+Up / Down) or through the
    // history (Ctrl+[ / Ctrl+]) happens in the editor behind; composition mode
    // then shows what the editor shows, as long as that is text.
    auto follow = [this] {
        if (!m_composition || !m_active)
            return;
        QList<BinderItem *> texts;
        for (BinderItem *it : m_active->items())
            if (it->hasText())
                texts << it;
        if (!texts.isEmpty())
            m_composition->showItems(texts, m_active->mode() == ViewMode::Combined);
    };
    connect(m_composition, &CompositionWindow::navigate, this, [this, follow](bool next) {
        a[next ? QStringLiteral("nextDoc") : QStringLiteral("prevDoc")]->trigger();
        follow();
    });
    connect(m_composition, &CompositionWindow::historyRequested, this, [this, follow](bool back) {
        if (back)
            m_active->goBack();
        else
            m_active->goForward();
        follow();
    });
    shareShortcuts(m_composition);
}

void MainWindow::importFiles()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Import Files"), QDir::homePath(),
                                                            tr("All files (*);;") + importer::textFileFilters().first());
    if (files.isEmpty())
        return;
    int row = -1;
    BinderItem *parent = insertionPoint(&row);
    QStringList warnings;
    const auto items = importer::importFiles(m_project.get(), files, parent, row, &warnings);
    if (!warnings.isEmpty())
        QMessageBox::information(this, tr("Import Files"), warnings.join(QLatin1Char('\n')));
    if (!items.isEmpty())
        m_binder->select(items, true);
}

void MainWindow::backupNow(bool chooseLocation)
{
    if (!chooseLocation && !backupFolderReady(AskFolder::Always))
        return;
    QString dir = AppSettings::instance().backupDir;
    if (chooseLocation) {
        dir = QFileDialog::getExistingDirectory(this, tr("Back Up To"), QDir::homePath());
        if (dir.isEmpty())
            return;
    }
    QString out, err;
    QStringList notes;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = backup::backupProject(m_project.get(), dir, chooseLocation ? 0 : AppSettings::instance().backupKeep, &out, &err,
                                          chooseLocation ? backup::Where::AsChosen : backup::Where::BackupFolder, nullptr, &notes);
    QApplication::restoreOverrideCursor();
    // 0.93.0: older backups that the clean-up could not delete are named in the same message
    const QString left = notes.isEmpty() ? QString()
                                         : QStringLiteral("\n\n")
                                               + tr("%n older backup(s) could not be deleted and (stays|stay) in the backup folder:\n%1",
                                                    nullptr, int(notes.size()))
                                                     .arg(notes.join(QLatin1Char('\n')));
    m_lastBackupCleanupNote = left.trimmed();
    if (ok && !err.isEmpty()) // saved, but some files could not be read (0.20)
        QMessageBox::warning(this, tr("Back Up"), tr("Backup saved:\n%1\n\n%2").arg(out, err) + left);
    else if (ok && !left.isEmpty())
        QMessageBox::warning(this, tr("Back Up"), tr("Backup saved:\n%1").arg(out) + left);
    else if (ok) {
        // 0.94.0 (item 85): no box that waits for OK; the line under the binder says so, the link shows the folder and
        // the tooltip names the file
        const QString folder = QFileInfo(out).absolutePath();
        showMessage(tr("Backup saved."), 10000, tr("Show Folder"), [folder] { QDesktopServices::openUrl(QUrl::fromLocalFile(folder)); },
                    QDir::toNativeSeparators(out));
    } else
        QMessageBox::warning(this, tr("Back Up"), err);
}

bool MainWindow::backupFolderReady(AskFolder ask, bool tell)
{
    AppSettings &s = AppSettings::instance();
    if (!portable::active() || !s.backupDir.trimmed().isEmpty())
        return true;
    // (test runs: also not with QB_SKIP_FIRST_START, which the runners set; it is the first start's question again)
    const bool dialogs = (!QB_TEST_ENV_SET("QB_NO_DIALOGS") && !QB_TEST_ENV_SET("QB_SKIP_FIRST_START"))
                         || QB_TEST_ENV_SET("QB_TEST_ASK_BACKUP_FOLDER");
    if (dialogs && (ask == AskFolder::Always || (ask == AskFolder::Once && !m_backupFolderAsked))) {
        m_backupFolderAsked = true;
        QMessageBox box(QMessageBox::Question, tr("Backups"),
                        tr("No folder for backups has been chosen yet, so no backup is made. Choose one now?\n\nBest on "
                           "another drive (a USB stick, a second disk, a folder your sync program copies): the backups "
                           "should outlive a failing disk. You can change it later in File > Options > Backup."),
                        QMessageBox::NoButton, this);
        box.setObjectName(QStringLiteral("backupFolderQuestion"));
        QPushButton *choose = box.addButton(tr("Choose Folder…"), QMessageBox::AcceptRole);
        QPushButton *later = box.addButton(tr("Not Now"), QMessageBox::RejectRole);
        box.setDefaultButton(choose);
        box.setEscapeButton(later);
        box.exec();
        if (box.clickedButton() == choose) {
            const QString d = QB_TEST_ENV_SET("QB_TEST_BACKUP_FOLDER")
                                  ? QB_TEST_ENV("QB_TEST_BACKUP_FOLDER")
                                  : QFileDialog::getExistingDirectory(this, tr("Folder for Backups"), QDir::homePath());
            if (!d.isEmpty()) {
                s.backupDir = QDir::fromNativeSeparators(d);
                s.save();
                updateBackupState();
                return true;
            }
        }
    }
    if (tell)
        showStatusNote(tr("No backup was made: no folder for backups has been chosen (File > Options > Backup)."),
                                 15000);
    return false;
}

void MainWindow::updateBackupState()
{
    if (!m_panes[0])
        return;
    const AppSettings &s = AppSettings::instance();
    const bool off = portable::active() && s.backupDir.trimmed().isEmpty()
                     && (s.backupOnClose || s.backupOnOpen || s.backupOnManualSave);
    QString html, tip;
    if (off) {
        // the text's own color, underlined: a link's blue is hard to read on a dark theme. Taken from the program's
        // palette: the label's own palette may not have followed a change of theme yet when this runs (W4b run 6: black
        // on the dark status bar)
        html = QStringLiteral("<a href=\"backup\" style=\"color:%1\">%2</a>")
                   .arg(QApplication::palette(this).color(QPalette::WindowText).name(), tr("No backups").toHtmlEscaped());
        tip = tr("Automatic backups are not made until a folder for them is chosen: click here, or File > Options > Backup.");
    }
    m_panes[0]->footerStatus()->setBackup(html, tip, off);
}

void MainWindow::restoreBackup()
{
    if (!m_project) {
        restoreOtherBackup();
        return;
    }
    const QString dir = AppSettings::instance().backupDir;
    const QStringList own = backup::backupsFor(m_project.get(), dir);
    // 0.93.0: backups made while the backup folder was out of reach wait in the program's work folder
    const QStringList waiting = backup::waitingBackupsFor(m_project.get(), dir);
    // 0.91.0: the backups of the project's own folder of 0.70.0 to 0.90.4 stay where they are and are offered too
    const QStringList older = backup::formerBackupsFor(m_project.get(), dir);
    const QString olderFolder = QFileInfo(backup::formerProjectFolder(m_project.get(), dir)).fileName();
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("restoreBackupDialog"));
    dlg.setWindowTitle(tr("Restore From Backup"));
    auto *lay = new QVBoxLayout(&dlg);
    auto *intro = new QLabel(tr("The backups of \"%1\", newest first. The one you choose is unpacked into a new folder "
                                "beside the project and opened from there; the project you have open now is not changed.")
                                 .arg(m_project->title()),
                             &dlg);
    intro->setWordWrap(true);
    lay->addWidget(intro);
    auto *list = new QTreeWidget(&dlg);
    list->setObjectName(QStringLiteral("restoreBackupList"));
    list->setRootIsDecorated(false);
    list->setHeaderLabels({tr("Made"), tr("Size"), tr("State")});
    const QSet<QString> waitingSet(waiting.begin(), waiting.end());
    auto addRows = [&](const QStringList &files, bool olderKind) {
        for (int i = int(files.size()) - 1; i >= 0; --i) {
            const QFileInfo fi(files.at(i));
            auto *row = new QTreeWidgetItem(list);
            row->setText(0, QLocale().toString(fi.lastModified(), QStringLiteral("yyyy-MM-dd HH:mm")));
            row->setText(1, QLocale().formattedDataSize(fi.size()));
            QString state = fi.completeBaseName().contains(QLatin1String(" (incomplete")) ? tr("incomplete") : tr("complete");
            if (fi.fileName().endsWith(QLatin1String(".zip.gpg"))) // 0.99.0
                state += tr(", encrypted");
            if (olderKind)
                state += tr(" (in the folder \"%1\")").arg(olderFolder);
            if (waitingSet.contains(files.at(i)))
                state += tr(", waiting (not yet in the backup folder)");
            row->setText(2, state);
            row->setData(0, Qt::UserRole, fi.absoluteFilePath());
            row->setToolTip(0, QDir::toNativeSeparators(fi.absoluteFilePath()));
        }
    };
    // the backups of the folder and those that wait for it, in one list by their time (newest first below)
    QStringList together = own + waiting;
    std::stable_sort(together.begin(), together.end(),
                     [](const QString &x, const QString &y) { return QFileInfo(x).lastModified() < QFileInfo(y).lastModified(); });
    addRows(together, false);
    addRows(older, true);
    list->resizeColumnToContents(0);
    list->resizeColumnToContents(1);
    if (list->topLevelItemCount() > 0)
        list->setCurrentItem(list->topLevelItem(0));
    lay->addWidget(list);
    auto *buttons = new QDialogButtonBox(&dlg);
    QPushButton *go = buttons->addButton(tr("Restore and Open"), QDialogButtonBox::AcceptRole);
    go->setObjectName(QStringLiteral("restoreBackupGo"));
    // 0.113.0: a backup that is not in the list, for example of a project that this device has never had
    bool elsewhere = false;
    QPushButton *other = buttons->addButton(tr("Another Backup File..."), QDialogButtonBox::ActionRole);
    other->setObjectName(QStringLiteral("restoreBackupOther"));
    connect(other, &QPushButton::clicked, &dlg, [&dlg, &elsewhere] {
        elsewhere = true;
        dlg.reject();
    });
    buttons->addButton(QDialogButtonBox::Cancel);
    go->setEnabled(list->topLevelItemCount() > 0);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(buttons);
    dlg.resize(640, 360);
    if (list->topLevelItemCount() == 0) {
        auto *none = new QLabel(tr("There is no backup of this project in the backup folder yet (File > Back Up > Back Up Now "
                                   "makes one)."),
                                &dlg);
        none->setWordWrap(true);
        lay->insertWidget(2, none);
    }
    const bool chosen = dlg.exec() == QDialog::Accepted;
    if (elsewhere)
        restoreOtherBackup();
    else if (chosen && list->currentItem())
        restoreBackupFile(list->currentItem()->data(0, Qt::UserRole).toString());
}

void MainWindow::restoreOtherBackup()
{
    const QString zip = QFileDialog::getOpenFileName(this, tr("Choose a Backup"), backup::folderToLookIn(AppSettings::instance().backupDir),
                                                     tr("Backups (*.zip *.zip.gpg)"));
    if (!zip.isEmpty())
        restoreBackupFile(zip);
}

void MainWindow::moveOldBackups()
{
    if (!m_project)
        return;
    if (!backupFolderReady(AskFolder::Always, false))
        return;
    const AppSettings &s = AppSettings::instance();
    const QString dir = s.backupDir.trimmed().isEmpty() ? backup::defaultDirectory() : s.backupDir;
    const QStringList old = backup::formerBackupsFor(m_project.get(), dir);
    if (old.isEmpty()) {
        m_lastMoveOldText = tr("There are no old backups of this project to move: the folder that versions 0.70.0 to 0.90.4 kept "
                               "for it holds none.");
        QMessageBox::information(this, tr("Move Old Backups"), m_lastMoveOldText);
        return;
    }
    const QString folder = QDir::toNativeSeparators(backup::formerProjectFolder(m_project.get(), dir));
    QMessageBox ask(QMessageBox::Question, tr("Move Old Backups"),
                    tr("%n old backup(s) of this project (is|are) in its own folder inside the backup folder:\n%1\n\nVersions "
                       "0.70.0 to 0.90.4 kept them there. Move them into the backup folder itself, under their names? A "
                       "backup whose name is already there stays where it is.",
                       nullptr, int(old.size()))
                        .arg(folder),
                    QMessageBox::NoButton, this);
    ask.setObjectName(QStringLiteral("moveOldBackupsAsk"));
    QPushButton *go = ask.addButton(tr("Move"), QMessageBox::AcceptRole);
    QPushButton *no = ask.addButton(QMessageBox::Cancel);
    ask.setDefaultButton(go);
    ask.setEscapeButton(no);
    ask.exec();
    if (ask.clickedButton() != go)
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const backup::MoveReport r = backup::moveFormerBackups(m_project.get(), dir);
    QApplication::restoreOverrideCursor();
    QString text = tr("%n backup(s) moved into the backup folder.", nullptr, int(r.moved.size()));
    if (!r.left.isEmpty())
        text += QStringLiteral("\n\n")
                + tr("%n backup(s) left where they were:\n%1", nullptr, int(r.left.size())).arg(r.left.join(QLatin1Char('\n')));
    if (r.folderRemoved)
        text += QStringLiteral("\n\n") + tr("The old folder is empty and was removed.");
    m_lastMoveOldText = text;
    QMessageBox box(r.left.isEmpty() ? QMessageBox::Information : QMessageBox::Warning, tr("Move Old Backups"), text,
                    QMessageBox::Ok, this);
    box.setObjectName(QStringLiteral("moveOldBackupsReport"));
    box.exec();
}

bool MainWindow::restoreBackupFile(const QString &zip)
{
    // beside the open project; without one, where the start window makes new projects (0.113.0)
    const QString parent = m_project ? QFileInfo(m_project->displayFolder()).absolutePath() : StartDialog::newProjectFolder();
    // 0.99.0 (item 113): an encrypted backup needs a key of it unlocked here (asked), or the message with Import Keys
    QString words; // (0.113.0: of the project's recovery sheet, on a device without access)
    if (!ui::unlockForFile(this, zip, tr("Restore From Backup"), &words)) {
        m_lastRestoreText = tr("The backup could not be restored: %1").arg(crypto::errorText(crypto::Error::Locked));
        return false;
    }
    QString projectFile, err, fontNote;
    const QString dest = backup::restore(zip, parent, &projectFile, &err, nullptr, words, &fontNote, AppSettings::instance().backupDir.isEmpty() ? backup::defaultDirectory() : AppSettings::instance().backupDir);
    words.clear();
    m_lastRestored = projectFile;
    if (dest.isEmpty() || projectFile.isEmpty()) {
        // form 3: not restored
        m_lastRestoreText = tr("The backup could not be restored: %1").arg(err.isEmpty() ? tr("no project in it") : err);
        QMessageBox failed(QMessageBox::Warning, tr("Restore From Backup: Not Restored"), m_lastRestoreText, QMessageBox::Ok, this);
        failed.setObjectName(QStringLiteral("restoreFailed"));
        failed.exec();
        return false;
    }
    // a project in this program's format gets a title that says what it is, so the two are not mistaken
    // for one another (its backups have their own folder anyway)
    // 0.93.0: a title that could not be saved is said
    QString titleNote;
    if (!projectFile.endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive)) {
        QString why;
        if (std::unique_ptr<Project> r = Project::open(projectFile, &why)) {
            r->setTitle(tr("%1 (restored %2)").arg(r->title(), QLocale().toString(QDateTime::currentDateTime(), QStringLiteral("yyyy-MM-dd HH:mm"))));
            if (!r->save(&why))
                titleNote = tr("The title of the restored project could not be marked \"(restored ...)\", so it has the title of "
                               "the project it was made from: %1")
                                .arg(why);
        } else {
            titleNote = tr("The restored project could not be opened to mark its title \"(restored ...)\": %1").arg(why);
        }
    }
    // form 2: restored incompletely (files are named in err); form 1: restored
    const bool incomplete = !err.isEmpty();
    QString text = incomplete ? tr("The backup was restored INCOMPLETELY into:\n%1\n\n%2").arg(QDir::toNativeSeparators(dest), err)
                              : tr("The backup was restored into:\n%1").arg(QDir::toNativeSeparators(dest));
    if (!titleNote.isEmpty())
        text += QStringLiteral("\n\n") + titleNote;
    if (!fontNote.isEmpty()) // 0.114.0: fonts that are nowhere: no text is missing
        text += QStringLiteral("\n\n") + fontNote;
    m_lastRestoreText = text;
    if (QB_TEST_ENV_SET("QB_NO_DIALOGS")) {
        if (closeProject())
            openProject(projectFile);
        return true;
    }
    QMessageBox box(incomplete || !titleNote.isEmpty() ? QMessageBox::Warning : QMessageBox::Information,
                    incomplete ? tr("Restore From Backup: Restored Incompletely") : tr("Restore From Backup"),
                    text + QStringLiteral("\n\n")
                        + (m_project ? tr("Open it now? The project open now is closed first (it stays as it is).") : tr("Open it now?")),
                    QMessageBox::NoButton, this);
    box.setObjectName(QStringLiteral("restoreResult"));
    QPushButton *open = box.addButton(tr("Open Restored Project"), QMessageBox::AcceptRole);
    QPushButton *later = box.addButton(tr("Not Now"), QMessageBox::RejectRole);
    box.setDefaultButton(open);
    box.setEscapeButton(later);
    box.exec();
    if (box.clickedButton() == open && closeProject())
        openProject(projectFile);
    return true;
}

void MainWindow::convertFileTool()
{
    const QString in = QFileDialog::getOpenFileName(this, tr("Convert File — choose a Markdown or RTF file"), QDir::homePath(),
                                                    tr("Markdown or RTF (*.md *.markdown *.txt *.rtf)"));
    if (in.isEmpty())
        return;
    const bool toRtf = !in.endsWith(QLatin1String(".rtf"), Qt::CaseInsensitive);
    const QString suggested = QFileInfo(in).absolutePath() + QLatin1Char('/') + QFileInfo(in).completeBaseName()
                              + (toRtf ? QStringLiteral(".rtf") : QStringLiteral(".md"));
    const QString out = QFileDialog::getSaveFileName(this, tr("Save Converted File"), suggested,
                                                     toRtf ? tr("RTF (*.rtf)") : tr("Markdown (*.md)"));
    if (out.isEmpty())
        return;
    bool standard = false;
    if (!toRtf) {
        QMessageBox box(QMessageBox::Question, tr("Convert File"),
                        tr("Which kind of Markdown should be written?"), QMessageBox::NoButton, this);
        box.setInformativeText(tr("Standard Markdown separates paragraphs with empty lines; use it for other "
                                  "programs. %1 Markdown writes one paragraph per line, like the documents "
                                  "inside a project.")
                                   .arg(QLatin1String(QB_APP_NAME)));
        QPushButton *std = box.addButton(tr("Standard Markdown"), QMessageBox::AcceptRole);
        box.addButton(tr("%1 Markdown").arg(QLatin1String(QB_APP_NAME)), QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == box.button(QMessageBox::Cancel))
            return;
        standard = box.clickedButton() == std;
    }
    QString err;
    const Formatting f = m_project ? m_project->formatting : Formatting();
    if (convertFile(in, out, f, &err, standard))
        QMessageBox::information(this, tr("Convert File"), tr("Saved\n%1").arg(out));
    else
        QMessageBox::warning(this, tr("Convert File"), err);
}

bool MainWindow::canPrint() const
{
    if (!m_project || !m_active)
        return false;
    switch (m_active->mode()) {
    case ViewMode::Single:
    case ViewMode::Combined: return !m_active->textView()->items().isEmpty();
    case ViewMode::Corkboard: return !m_active->corkboard()->shownItems().isEmpty();
    case ViewMode::Outliner: return !m_active->outliner()->listedRows(false).isEmpty();
    case ViewMode::Media: {
        const BinderItem *it = m_active->items().value(0);
        return it && (it->type == ItemType::Image || it->type == ItemType::Pdf || it->type == ItemType::WebPage);
    }
    case ViewMode::Empty: break;
    }
    return false;
}

void MainWindow::printDocument()
{
    if (!canPrint())
        return;
    const printing::Job job = printing::currentJob(m_active, editor());
    if (job.kind == printing::Kind::None)
        return;
    const PrintSettings s = PrintSettings::ofProject(m_project.get());
    QPrinter printer(QPrinter::HighResolution);
    printing::preparePrinter(&printer, job, s);
    QPrintDialog dlg(&printer, this);
    dlg.setWindowTitle(tr("Print %1").arg(job.title.isEmpty() ? printing::describe(job) : QStringLiteral("\u201c%1\u201d").arg(job.title)));
    dlg.setOption(QAbstractPrintDialog::PrintPageRange, true);
    dlg.setOption(QAbstractPrintDialog::PrintSelection, job.hasSelection());
    if (dlg.exec() != QDialog::Accepted)
        return;
    QString err;
    int pages = 0;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = printing::render(job, s, &printer, &err, &pages);
    QApplication::restoreOverrideCursor();
    if (!ok) {
        QMessageBox::warning(this, tr("Print"), err.isEmpty() ? tr("Printing did not work.") : err);
        return;
    }
    showStatusNote(tr("Printed: %1 (%Ln page(s))", "", pages).arg(printing::describe(job)), 6000);
}

void MainWindow::printPreview(const PrintSettings *settings)
{
    if (!canPrint())
        return;
    const printing::Job job = printing::currentJob(m_active, editor());
    if (job.kind == printing::Kind::None)
        return;
    const PrintSettings s = settings ? *settings : PrintSettings::ofProject(m_project.get());
    QPrinter printer(QPrinter::HighResolution);
    printing::preparePrinter(&printer, job, s);
    QPrintPreviewDialog dlg(&printer, this);
    dlg.setObjectName(QStringLiteral("printPreviewDialog"));
    dlg.setWindowTitle(tr("Print Preview \u2013 %1").arg(job.title.isEmpty() ? printing::describe(job) : job.title));
    QString err;
    connect(&dlg, &QPrintPreviewDialog::paintRequested, this, [&job, &s, &err](QPrinter *pr) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        if (!printing::render(job, s, pr, &err))
            QPainter(pr).drawText(QPointF(100, 300), err); // the reason, on the page
        QApplication::restoreOverrideCursor();
    });
    dlg.resize(qMin(1100, width() - 40), qMin(900, height() - 20));
    windowcare::addCloseButton(&dlg); // 0.90.1 (UR-16): Qt's preview has no Close button
    dlg.exec();
}

void MainWindow::showPrintSettings()
{
    if (!m_project)
        return;
    PrintSettings current = PrintSettings::ofProject(m_project.get());
    if (current.fontFamily.isEmpty()) {
        // "One font" starts with the project's font
        current.fontFamily = display::resolvedFontFamily(m_project->formatting);
        current.fontSize = m_project->formatting.fontSize;
    }
    PrintSettingsDialog dlg(current, this);
    dlg.setPapersFunction([this, &dlg](const PageSetup &printed) -> std::optional<PageSetup> {
        UnsavedPapers unsaved;
        unsaved.printed = printed;
        if (!PapersDialog::edit(m_project.get(), &dlg, unsaved))
            return std::nullopt;
        updateViewButtons();
        return PrintSettings::ofProject(m_project.get()).page;
    });
    // open at the kind of printout the editor shows
    switch (m_active ? m_active->mode() : ViewMode::Empty) {
    case ViewMode::Single:
    case ViewMode::Combined: dlg.showTab(PrintSettingsDialog::TextTab); break;
    case ViewMode::Corkboard: dlg.showTab(PrintSettingsDialog::CardsTab); break;
    case ViewMode::Outliner: dlg.showTab(PrintSettingsDialog::OutlinerTab); break;
    default: dlg.showTab(PrintSettingsDialog::PageTab); break;
    }
    if (canPrint())
        dlg.setPreviewFunction([this](const PrintSettings &s) { printPreview(&s); });
    if (dlg.exec() != QDialog::Accepted)
        return;
    const PrintSettings s = dlg.settings();
    PrintSettings::storeInProject(m_project.get(), s);
    if (dlg.useForNewProjects()) {
        AppSettings &as = AppSettings::instance();
        as.newPrintSettings = QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(s.toVariant())).toJson(QJsonDocument::Compact));
        PrintSettings::setStandardMap(s.toVariant());
        // the printer's paper suggested for new projects is now this one (0.112.0)
        QVariantMap others = ProjectPapers::standardOthers();
        if (others.remove(QStringLiteral("printed"))) {
            as.newPapers = QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(others)).toJson(QJsonDocument::Compact));
            ProjectPapers::setStandardOthers(others);
        }
        as.save();
    }
}

void MainWindow::installPackage(const QString &file)
{
    bool restart = false;
    if (!runInstallPackage(this, file, &restart))
        return;
    AppSettings::instance().notifyChanged(); // themes may have changed
    if (restart)
        restartApplication();
}

void MainWindow::showAddonManager()
{
    AddonManagerDialog dlg(this);
    connect(&dlg, &AddonManagerDialog::contentChanged, this, [] { AppSettings::instance().notifyChanged(); });
    dlg.exec();
    if (dlg.restartRequested()) {
        if (ask::question(this, tr("Add-on Manager"),
                                  tr("The changes take effect after a restart. Restart %1 now?").arg(QLatin1String(QB_APP_NAME)), QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes)
            == QMessageBox::Yes)
            restartApplication();
    }
}

void MainWindow::restartApplication()
{
    const QString projectFile = m_project ? m_project->displayFile() : QString();
    if (!closeProject())
        return;
    // closeProject saved everything and released the project; reopen it afterwards
    if (!projectFile.isEmpty())
        AppSettings::instance().addRecent(projectFile);
    AppSettings::instance().save();
    if (!relaunchApplication()) {
        QMessageBox::warning(this, tr("Restart"), tr("%1 could not be started again. Please start it yourself.")
                                                      .arg(QLatin1String(QB_APP_NAME)));
    }
    m_closing = true;
    close();
    QCoreApplication::quit();
}

bool MainWindow::closeThenExit(const std::function<bool()> &run)
{
    const QString projectFile = m_project ? m_project->displayFile() : QString();
    if (!closeProject())
        return false;
    if (!projectFile.isEmpty())
        AppSettings::instance().addRecent(projectFile);
    AppSettings::instance().save();
    if (!run()) {
        if (!projectFile.isEmpty())
            openProject(projectFile);
        return false;
    }
    m_closing = true;
    close();
    QCoreApplication::quit();
    return true;
}

void MainWindow::showStartNotice()
{
    const QString notice = addons::takeStartNotice();
    if (!notice.isEmpty())
        QMessageBox::warning(this, tr("Program Update"), notice);
}

// 0.94.0: the question about the application menu is part of the first start's page (FirstStartDialog); this is the
// one for a program that was started before and has not answered it yet
void MainWindow::offerDesktopIntegration()
{
    if (!appmenu::runsFromAppImage())
        return;
    const QString appimage = appmenu::appImagePath();
    QSettings s;
    const QString done = s.value(QStringLiteral("app/integrated")).toString();
    if (done == appimage) {
        integrateDesktop(true); // refresh silently (icon, mime type)
        return;
    }
    if (s.value(QStringLiteral("app/integrationDeclined")).toString() == appimage)
        return;
    askApplicationMenu(tr("Application Menu"),
                       tr("Add %1 to the application menu so you can start it like any other program and open "
                          "projects by double-clicking them?\n\nYou can do this later with Help > Add to Application Menu.")
                           .arg(QLatin1String(QB_APP_NAME)),
                       true);
}

// The question with the check box for the move to ~/Applications; yes: the entry is made.
void MainWindow::askApplicationMenu(const QString &title, const QString &text, bool canDecline)
{
    QMessageBox box(QMessageBox::Question, title, text, QMessageBox::NoButton, this);
    QCheckBox *move = nullptr;
    if (appmenu::canMove()) {
        move = new QCheckBox(tr("Move the AppImage to %1, a fixed place the menu entry starts it from")
                                 .arg(QDir::toNativeSeparators(appmenu::applicationsFolder())),
                             &box);
        move->setObjectName(QStringLiteral("moveAppImage"));
        move->setChecked(true);
        box.setCheckBox(move);
    }
    QPushButton *yes = box.addButton(tr("Add to Application Menu"), QMessageBox::AcceptRole);
    box.addButton(canDecline ? tr("Not Now") : tr("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(yes);
    box.exec();
    if (box.clickedButton() == yes)
        addToApplicationMenu(move && move->isChecked(), false);
    else if (canDecline)
        QSettings().setValue(QStringLiteral("app/integrationDeclined"), appmenu::appImagePath());
}

void MainWindow::applyFirstStartMenuChoice(bool add, bool moveAppImage)
{
    if (!appmenu::runsFromAppImage())
        return;
    if (add)
        addToApplicationMenu(moveAppImage, true); // no box when it worked
    else
        QSettings().setValue(QStringLiteral("app/integrationDeclined"), appmenu::appImagePath());
}

void MainWindow::integrateDesktop(bool quiet) { addToApplicationMenu(false, quiet); }

// Makes the entry (and moves the AppImage first when asked). A failure gets a message; success only a note in the
// footer, none when quiet.
void MainWindow::addToApplicationMenu(bool moveAppImage, bool quiet)
{
    QList<appmenu::ToolAction> tools;
    // writing tools that run on their own (the scratch pad) become actions of the menu entry; the desktop can
    // give them a shortcut that works in every program
    for (const tools::Command &c : toolhost::host().allCommands()) {
        if (!c.standalone)
            continue;
        appmenu::ToolAction t;
        t.id = c.key;
        t.id.replace(QLatin1Char('.'), QLatin1Char('-'));
        t.name = c.text;
        t.name.remove(QLatin1Char('&'));
        if (t.name.endsWith(QChar(0x2026)))
            t.name.chop(1);
        t.key = c.key;
        tools << t;
    }
    const appmenu::Result r = appmenu::add(moveAppImage, tools);
    updateApplicationMenuAction();
    if (!r.ok) {
        QMessageBox::warning(this, tr("Application Menu"), tr("The menu entry could not be made.\n\n%1").arg(r.error));
        return;
    }
    QStringList problems;
    if (!r.moveError.isEmpty())
        problems << tr("The AppImage could not be moved to %1 (%2). The menu entry starts it where it is; if you move the "
                       "file yourself, choose Help > Remove From Application Menu and then Add to Application Menu again.")
                        .arg(QDir::toNativeSeparators(appmenu::applicationsFolder()), r.moveError);
    if (!r.iconCopied)
        problems << tr("The program's icon could not be copied, so the menu entry shows no icon.");
    if (!problems.isEmpty())
        QMessageBox::warning(this, tr("Application Menu"), problems.join(QStringLiteral("\n\n")));
    else if (!quiet)
        showStatusNote(tr("%1 is in the application menu now (%2).").arg(QLatin1String(QB_APP_NAME), QDir::toNativeSeparators(r.exec)), 8000);
}

void MainWindow::removeFromApplicationMenu()
{
    QString err;
    if (!appmenu::remove(&err)) {
        QMessageBox::warning(this, tr("Application Menu"), tr("The menu entry could not be removed.\n\n%1").arg(err));
        return;
    }
    updateApplicationMenuAction();
    showStatusNote(tr("%1 is no longer in the application menu.").arg(QLatin1String(QB_APP_NAME)), 8000);
}

// Help > Add to Application Menu / Remove From Application Menu follows the state of the entry
void MainWindow::updateApplicationMenuAction()
{
    QAction *ac = a.value(QStringLiteral("integrate"));
    if (!ac)
        return;
    ac->setText(appmenu::hasEntry() ? tr("Remove From &Application Menu") : tr("Add to &Application Menu…"));
}

// ------------------------------------------------------------------ options carried out here (0.21)

bool MainWindow::manualSave()
{
    if (!m_project)
        return false;
    QString err;
    QString boardErr;
    const bool boardsSaved = mindmaps::saveAll(m_project.get(), &boardErr); // 0.70.0: boards too, checked
    bool saved = m_project->save(&err);
    if (!boardsSaved) {
        saved = false;
        err = err.isEmpty() ? boardErr : err + QLatin1Char('\n') + boardErr;
    }
    if (!saved) {
        // 0.64.2: Scrivener has the .scriv open: told once per lock, then in the status bar, as for the
        // autosave (File > Save showed a warning box every time)
        if (!m_project->scrivenerLockRefused.isEmpty()) {
            emit m_project->saveFailed(err);
            return false;
        }
        noteSaveFailed(err, false); // the sign and the new attempts; this command answers with its own box
        QMessageBox::warning(this, tr("Save"), err);
        return false;
    }
    const AppSettings &s = AppSettings::instance();
    // File > Options > General > Saving: snapshots of the texts changed since the last File > Save
    if (s.snapshotOnManualSave) {
        int n = 0;
        for (const QString &id : editedSinceManualSave()) {
            BinderItem *it = m_project->item(id);
            if (it && it->hasText() && !m_project->isInTrash(it) && !snapshots::sameAsNewest(m_project.get(), id)
                && snapshots::take(m_project.get(), id, tr("Saved")))
                ++n;
        }
        if (n) {
            m_inspector->refreshAll();
            notifySnapshots(n);
        }
    }
    m_editedSinceSave.clear();
    // File > Options > Backup: a backup with each manual save
    if (s.backupOnManualSave && backupFolderReady(AskFolder::Once)) {
        QString out;
        bool waits = false;
        QStringList cleanupNotes;
        backup::FullDrive full;
        bool unchanged = false;
        const bool ok = backup::backupProject(m_project.get(), s.backupDir, s.backupKeep, &out, &err, backup::Where::BackupFolder, &waits,
                                              &cleanupNotes, nullptr, &full, &unchanged);
        tellBackupCleanup(cleanupNotes);
        if (full.full) { // 0.111.0: the notice comes once, the short line at every save
            if (full.tell)
                tellBackupDriveFull(err);
            else
                showStatusNote(tr("The drive for the backups is nearly full."), 15000);
            return true;
        }
        if (!ok && waits) // 0.90.3: made, but not in the backup folder yet: its own text says so (and where it is kept)
            showStatusNote(QString(err).replace(QLatin1String("\n\n"), QLatin1String(" ")), 20000);
        else if (!ok)
            showStatusNote(tr("The backup could not be made: %1").arg(err), 15000);
        else if (!err.isEmpty()) // 0.65.0 (audit F03)
            showStatusNote(err, 15000);
        // 0.92.0 (audit finding QBA-F07): also a notice, as at closing (before: the status bar alone, for 15 s)
        if (!ok || !err.isEmpty())
            tellManualBackupProblem(ok, waits, err);
    }
    return true;
}

// 0.92.0: the backup that goes with a manual save failed, is incomplete, or waits outside the backup folder. The save
// itself worked. A notice beside the text that does not take the keyboard; once per cause until the program quits
// (the status bar says it every time), so that it does not come back at every save while the cause lasts.
void MainWindow::tellManualBackupProblem(bool made, bool waits, const QString &why)
{
    const QString msg = waits  ? why
                        : made ? tr("Your changes are saved. The backup made with this save is incomplete.\n\n%1").arg(why)
                               : tr("Your changes are saved, but the backup that goes with each manual save could not be made.\n\n%1").arg(why);
    m_lastBackupProblem = msg;
    // the cause without what differs from save to save (the date and time in a backup's name)
    QString cause = why;
    static const QRegularExpression stamp(QStringLiteral("\\d{4}-\\d{2}-\\d{2} \\d{2}-\\d{2}-\\d{2}( \\(\\d+\\))?"));
    cause.remove(stamp);
    if (m_backupCausesTold.contains(cause))
        return;
    m_backupCausesTold.insert(cause);
    auto *box = new QMessageBox(QMessageBox::Warning, tr("Backup"), msg, QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName(QStringLiteral("manualBackupNotice"));
    placeBesideText(box);
    showWithoutTakingKeys(box, box->button(QMessageBox::Ok));
    QTimer::singleShot(0, box, [this, box] { placeBesideText(box); });
}

QStringList MainWindow::editedSinceManualSave() const
{
    QStringList out(m_editedSinceSave.cbegin(), m_editedSinceSave.cend());
    out.sort();
    return out;
}

void MainWindow::notifySnapshots(int count)
{
    if (count > 0 && AppSettings::instance().snapshotNotify)
        showStatusNote(tr("Snapshot taken of %Ln document(s).", "", count), 5000);
}

void MainWindow::noteInput(const QDateTime &when)
{
    m_lastInput = when;
}

bool MainWindow::autoQuitDue() const
{
    const AppSettings &s = AppSettings::instance();
    return s.autoQuit && !m_closing && m_lastInput.isValid()
           && m_lastInput.secsTo(QDateTime::currentDateTime()) >= qint64(qMax(1, s.autoQuitMinutes)) * 60
           && !QApplication::activeModalWidget();
}

// 0.104.0 (item 235): Help > Uninstall (ui/UninstallDialog.h, core/Uninstall.h)
void MainWindow::uninstallProgram()
{
    const uninstall::Plan plan = uninstall::plan(uninstallui::keptPlaces(this));
    UninstallDialog dlg(plan, uninstallui::hasKeys(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const bool exitAfter = !QB_TEST_ENV_SET("QB_TEST_UNINSTALL_NO_EXIT");
    QStringList failed;
    if (uninstallui::run(this, plan, exitAfter, &failed) || failed.isEmpty())
        return;   // (everything went: the program ended; or the project was not closed: nothing was removed)
    QMessageBox::warning(this, tr("Uninstall %1").arg(QLatin1String(QB_APP_NAME)),
                         tr("These could not be removed; delete them by hand:\n%1").arg(failed.join(QLatin1Char('\n'))));
    if (exitAfter) {
        std::fflush(nullptr);
        std::_Exit(1);   // (the rest is gone: nothing may be written again)
    }
}

} // namespace qb
