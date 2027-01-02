#include "ui/StoryWindow.h"

#include "core/BinderModel.h"
#include "core/ItemIcons.h"
#include "core/Objects.h"
#include "core/Project.h"

#include <QAction>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QHash>
#include <QPushButton>
#include <QScreen>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QHBoxLayout>

namespace qb {
namespace story {

namespace {

struct S {
    Q_DECLARE_TR_FUNCTIONS(Story)
};

QHash<Project *, QPointer<StoryWindow>> &windows()
{
    static QHash<Project *, QPointer<StoryWindow>> w;
    return w;
}

} // namespace

StoryWindow::StoryWindow(Project *project, QWidget *parent) : QMainWindow(parent, Qt::Window), m_project(project), m_board(Board::of(project))
{
    setObjectName(QStringLiteral("storyWindow"));
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(S::tr("Story: %1").arg(project->title()));
    m_who = new Appearances(project, this);
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("storyTabs"));
    m_tabs->setDocumentMode(true);
    setCentralWidget(m_tabs);
    m_appears = new AppearsPage(project, m_who, m_tabs);
    m_plot = new PlotPage(project, m_who, m_tabs);
    m_time = new TimePage(project, m_who, m_tabs);
    m_tabs->addTab(m_appears, S::tr("Who Appears Where"));
    m_tabs->addTab(m_plot, S::tr("Plot Grid"));
    m_tabs->addTab(m_time, S::tr("Timeline"));

    auto *corner = new QWidget(m_tabs);
    auto *cl = new QHBoxLayout(corner);
    cl->setContentsMargins(0, 0, 4, 0);
    cl->setSpacing(2);
    m_undo = new QAction(icons::action(QStringLiteral("edit-undo")), S::tr("Undo"), this);
    m_undo->setObjectName(QStringLiteral("storyUndo"));
    m_undo->setShortcuts(QKeySequence::Undo);
    m_redo = new QAction(icons::action(QStringLiteral("edit-redo")), S::tr("Redo"), this);
    m_redo->setObjectName(QStringLiteral("storyRedo"));
    m_redo->setShortcuts(QKeySequence::Redo);
    for (QAction *a : {m_undo, m_redo}) {
        addAction(a);
        auto *b = new QToolButton(corner);
        b->setDefaultAction(a);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
#ifdef Q_OS_ANDROID
        b->setMinimumSize(34, 34); // (large enough for a finger)
#endif
        cl->addWidget(b);
    }
#ifdef Q_OS_ANDROID
    // (a window of a tablet has no title bar. Here it takes no room of its own; android/MobileCare.cpp would give the window a whole row for it)
    auto *closes = new QPushButton(S::tr("Close"), corner);
    closes->setObjectName(QStringLiteral("storyClose"));
    closes->setAutoDefault(false);
    closes->setFocusPolicy(Qt::NoFocus);
    closes->setMinimumHeight(32);
    connect(closes, &QPushButton::clicked, this, &QWidget::close);
    cl->addSpacing(6);
    cl->addWidget(closes);
    // (the tabs as high as a finger needs them, and as the buttons beside them: a corner gets no more height than they have)
    for (int i = 0; i < m_tabs->count(); ++i) {
        auto *high = new QWidget;
        high->setFixedSize(1, 30);
        high->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_tabs->tabBar()->setTabButton(i, QTabBar::LeftSide, high);
    }
#endif
    m_tabs->setCornerWidget(corner, Qt::TopRightCorner);
    auto *close = new QAction(this);
    close->setShortcuts(QKeySequence::Close);
    connect(close, &QAction::triggered, this, &QWidget::close);
    addAction(close);
    connect(m_undo, &QAction::triggered, this, [this] {
        commitAll();
        m_board->undo();
    });
    connect(m_redo, &QAction::triggered, this, [this] { m_board->redo(); });

    const QVariantMap state = project->uiState.value(QStringLiteral("story")).toMap();
    m_appears->restoreState(state.value(QStringLiteral("appears")).toMap());
    m_plot->restoreState(state.value(QStringLiteral("plot")).toMap());
    m_time->restoreState(state.value(QStringLiteral("time")).toMap());

    m_reload.setSingleShot(true);
    m_reload.setInterval(30);
    connect(&m_reload, &QTimer::timeout, this, [this] {
        const int t = m_tabs->currentIndex();
        if (!isVisible() || t < 0 || !m_old[t])
            return;
        if (page()->isTyping())
            return; // (it reloads itself when the typing ends)
        m_old[t] = false;
        page()->reload();
    });
    for (StoryPage *p : {static_cast<StoryPage *>(m_appears), static_cast<StoryPage *>(m_plot), static_cast<StoryPage *>(m_time)}) {
        connect(p, &StoryPage::openDocumentRequested, this, &StoryWindow::openDocumentRequested);
        connect(p, &StoryPage::openPassageRequested, this, &StoryWindow::openPassageRequested);
        connect(p, &StoryPage::openObjectRequested, this, &StoryWindow::openObjectRequested);
    }
    connect(m_board, &Board::changed, this, &StoryWindow::later);
    connect(m_board, &Board::undoChanged, this, &StoryWindow::showUndo);
    connect(m_who, &Appearances::rowsChanged, this, &StoryWindow::later);
    connect(m_who, &Appearances::namesChanged, this, &StoryWindow::later);
    connect(m_who, &Appearances::cellsChanged, this, [this] {
        // (while a long book is read the first time, the table is filled in steps that can be seen, not at each text)
        if (m_who->pending() > 0 && m_reload.isActive())
            return;
        for (bool &o : m_old)
            o = true;
        m_reload.start(m_who->pending() > 0 ? 250 : 30);
    });
    if (objects::Store *store = project->objects()) {
        connect(store, &objects::Store::schemaChanged, this, &StoryWindow::later);
        connect(store, &objects::Store::objectChanged, this, &StoryWindow::later);
    }
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int now) {
        // the scene that is chosen stays chosen in the next view
        QString scene;
        for (StoryPage *p : {static_cast<StoryPage *>(m_appears), static_cast<StoryPage *>(m_plot), static_cast<StoryPage *>(m_time)})
            if (p->property("storyShown").toBool()) {
                p->commit();
                scene = p->scene();
                p->setProperty("storyShown", false);
            }
        StoryPage *p = page(Tab(now));
        p->setProperty("storyShown", true);
        m_old[now] = true;
        if (isVisible())
            reloadNow();
        if (!scene.isEmpty())
            p->showScene(scene);
    });
    m_appears->setProperty("storyShown", true);
    m_tabs->setCurrentIndex(qBound(0, state.value(QStringLiteral("tab")).toInt(), 2));
    showUndo();
    const int em = QFontMetrics(font()).height();
    QSize size = state.value(QStringLiteral("size")).toSize();
    if (!size.isValid())
        size = QSize(em * 68, em * 44);
    if (const QScreen *s = screen())
        size = size.boundedTo(s->availableSize() - QSize(20, 60));
    resize(size);
}

StoryWindow *StoryWindow::existing(Project *project) { return windows().value(project); }

StoryWindow *StoryWindow::open(Project *project, Tab tab, const QString &scene, QWidget *parent)
{
    if (!project)
        return nullptr;
    StoryWindow *w = existing(project);
    if (!w) {
        w = new StoryWindow(project, parent);
        windows().insert(project, w);
        QObject::connect(project, &QObject::destroyed, [project] { windows().remove(project); });
    }
    w->showTab(tab);
    if (w->isMinimized())
        w->showNormal();
    w->show();
    w->raise();
    w->activateWindow();
    w->reloadNow();
    if (!scene.isEmpty())
        w->page()->showScene(scene);
    return w;
}

void StoryWindow::closeFor(Project *project)
{
    if (StoryWindow *w = existing(project)) {
        w->commitAll();
        w->close();
        delete w; // (the project goes next; nothing of it may be asked for later)
    }
    windows().remove(project);
}

void StoryWindow::keepTyped(Project *project)
{
    if (StoryWindow *w = existing(project)) {
        w->page()->keep();
        w->m_plot->keep();
    }
}

void StoryWindow::showTab(Tab tab) { m_tabs->setCurrentIndex(int(tab)); }

StoryWindow::Tab StoryWindow::tab() const { return Tab(qMax(0, m_tabs->currentIndex())); }

StoryPage *StoryWindow::page(Tab tab) const
{
    return tab == AppearsTab ? static_cast<StoryPage *>(m_appears) : tab == PlotTab ? static_cast<StoryPage *>(m_plot) : static_cast<StoryPage *>(m_time);
}

void StoryWindow::later()
{
    for (bool &o : m_old)
        o = true;
    if (!m_reload.isActive() || m_reload.interval() > 30)
        m_reload.start(30);
}

void StoryWindow::reloadNow()
{
    m_reload.stop();
    m_old[m_tabs->currentIndex()] = false;
    page()->reload();
}

void StoryWindow::commitAll()
{
    page()->commit();
    m_plot->commit();
}

void StoryWindow::showUndo()
{
    m_undo->setEnabled(m_board->canUndo());
    m_redo->setEnabled(m_board->canRedo());
    m_undo->setToolTip(m_board->canUndo() ? S::tr("Undo: %1").arg(m_board->undoText()) : S::tr("Undo"));
    m_redo->setToolTip(m_board->canRedo() ? S::tr("Redo: %1").arg(m_board->redoText()) : S::tr("Redo"));
}

void StoryWindow::saveState()
{
    if (!m_project)
        return;
    QVariantMap m;
    m.insert(QStringLiteral("tab"), m_tabs->currentIndex());
    if (!isMaximized() && !isFullScreen())
        m.insert(QStringLiteral("size"), size());
    else
        m.insert(QStringLiteral("size"), m_project->uiState.value(QStringLiteral("story")).toMap().value(QStringLiteral("size")));
    m.insert(QStringLiteral("appears"), m_appears->saveState());
    m.insert(QStringLiteral("plot"), m_plot->saveState());
    m.insert(QStringLiteral("time"), m_time->saveState());
    if (m_project->uiState.value(QStringLiteral("story")).toMap() != m) {
        m_project->uiState.insert(QStringLiteral("story"), m);
        m_project->markUiStateDirty();
    }
}

void StoryWindow::showEvent(QShowEvent *e)
{
    QMainWindow::showEvent(e);
    m_who->setActive(true);
    later();
}

void StoryWindow::hideEvent(QHideEvent *e)
{
    QMainWindow::hideEvent(e);
    m_who->setActive(false);
}

void StoryWindow::closeEvent(QCloseEvent *e)
{
    commitAll();
    saveState();
    QMainWindow::closeEvent(e);
}

void StoryWindow::changeEvent(QEvent *e)
{
    QMainWindow::changeEvent(e);
    if (e->type() == QEvent::ActivationChange && isActiveWindow())
        later(); // (whether the project can be changed may be another answer now)
    if (e->type() == QEvent::WindowStateChange)
        m_who->setActive(isVisible() && !isMinimized());
}

} // namespace story
} // namespace qb
