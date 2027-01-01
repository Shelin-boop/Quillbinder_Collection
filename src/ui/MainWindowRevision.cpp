// 0.116.0 (the revision pass): what the main window has to do with it: the two commands (Project > Revision Pass, Revision To-Do List),
// the to-do list as a tab of the inspector, the way from an item to its passage in the editor, and the marks shown in the text while
// that tab is in front. The marks themselves: core/RevisionMarks.h; the pages: ui/RevisionWindow.h.
#include "ui/MainWindow.h"

#include "core/DocumentStore.h"
#include "core/ItemIcons.h"
#include "core/Project.h"
#include "core/RevisionMarks.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "ui/Inspector.h"
#include "ui/RevisionList.h"
#include "ui/RevisionWindow.h"
#include "ui/TextColumnView.h"
#include "ui/TextEditor.h"
#include "ui/Theme.h"

#include <QAction>
#include <QTimer>

#include <algorithm>
#include <tuple>

namespace qb {

namespace {
const QString kTab = QStringLiteral("revision");
}

void MainWindow::createRevisionTab()
{
    m_revisionList = new RevisionList(m_inspector);
    m_inspector->addExtraTab(kTab, m_revisionList, icons::action(QStringLiteral("qb-revision-list")), tr("Revision To-Do List"));
    m_inspector->setExtraTabVisible(kTab, false); // (until the project has a mark or the function was used)
    connect(m_revisionList, &RevisionList::goTo, this, [this](const QString &id) { goToRevisionMark(id, false); });
    connect(m_revisionList, &RevisionList::toText, this, [this](const QString &id) { goToRevisionMark(id, true); });
    connect(m_revisionList, &RevisionList::shownChanged, this, [this](bool on) {
        if (on)
            lookForRevisionMarks();
        m_revisionShow->start();
    });
    connect(m_revisionList, &RevisionList::showDoneChanged, this, [this] { m_revisionShow->start(); });
    connect(m_revisionList, &RevisionList::currentChanged, this, [this] { m_revisionShow->start(); });
    m_revisionShow = new QTimer(this);
    m_revisionShow->setSingleShot(true);
    m_revisionShow->setInterval(60);
    connect(m_revisionShow, &QTimer::timeout, this, &MainWindow::showRevisionMarks);
    connect(&theme::Notifier::instance(), &theme::Notifier::changed, m_revisionShow, qOverload<>(&QTimer::start));
}

// A project came into the window. Nothing is written into it and no file of it is read unless it has marks
void MainWindow::revisionProjectOpened()
{
    m_revisionUsed = false;
    m_revisionLooked = false;
    m_revisionList->setMarks(nullptr, nullptr);
    const bool any = m_project && revision::Marks::anyIn(m_project->folderPath());
    m_inspector->setExtraTabVisible(kTab, any); // (a tab that was in front when the project was closed stays there)
    if (!any)
        return;
    // (a moment later: the texts come first)
    QTimer::singleShot(0, this, [this, project = QPointer<Project>(m_project.get())] {
        if (project && project == m_project.get())
            takeRevisionMarks();
    });
}

void MainWindow::takeRevisionMarks()
{
    revision::Marks *marks = m_project->revisionMarks();
    if (m_revisionList->marks() == marks)
        return;
    m_revisionList->setMarks(m_project.get(), marks);
    connect(marks, &revision::Marks::changed, this, [this] {
        updateRevisionTab();
        m_revisionShow->start();
    });
    connect(marks, &revision::Marks::moved, this, [this] { m_revisionShow->start(); });
    connect(marks, &revision::Marks::failed, this, [this](const QString &why) {
        showStatusNote(tr("A mark of the revision pass could not be written; it is tried again. (%1)").arg(why), 15000);
    });
    updateRevisionTab();
    if (m_revisionList->isVisible()) {
        lookForRevisionMarks();
        m_revisionShow->start();
    }
}

// Once for a project, when its list is looked at: passages that went into other documents while the project was open in an older
// Quillbinder or another program
void MainWindow::lookForRevisionMarks()
{
    if (!m_project || m_revisionLooked || !m_project->revisionMarksLoaded())
        return;
    m_revisionLooked = true;
    m_project->revisionMarks()->lookEverywhere();
}

void MainWindow::updateRevisionTab()
{
    const bool on = m_project && (m_revisionUsed || (m_project->revisionMarksLoaded() && m_project->revisionMarks()->count() > 0));
    if (m_inspector->extraTabVisible(kTab) != on)
        m_inspector->setExtraTabVisible(kTab, on);
}

void MainWindow::useRevision()
{
    if (m_revisionList->marks() != m_project->revisionMarks())
        takeRevisionMarks();
    m_revisionUsed = true;
    updateRevisionTab();
}

void MainWindow::openRevisionPass()
{
    if (!m_project)
        return;
    useRevision();
    TextEditor *e = m_active->currentEditor();
    BinderItem *it = e && e->item() ? e->item() : m_active->currentItem();
    if (m_revisionWindow) {
        if (m_revisionWindow->isMinimized())
            m_revisionWindow->showNormal();
        m_revisionWindow->show();
        m_revisionWindow->raise();
        m_revisionWindow->activateWindow();
        return;
    }
    m_revisionWindow = new RevisionWindow(m_project.get());
    if (it)
        m_revisionWindow->startAt(it->id, e ? e->textCursor().position() : 0);
    connect(m_revisionWindow, &RevisionWindow::toText, this, [this](const QString &id) {
        if (isMinimized())
            showNormal();
        raise();
        activateWindow();
        showRevisionList();
        m_revisionList->setCurrent(id);
        goToRevisionMark(id, true);
    });
    connect(m_revisionWindow, &QObject::destroyed, this, [this] { m_revisionShow->start(); });
    m_revisionWindow->show();
}

void MainWindow::showRevisionList()
{
    if (!m_project)
        return;
    useRevision();
    toolShowInspectorTab(kTab);
}

void MainWindow::keepRevisionNotes()
{
    m_revisionList->commitNote();
    if (m_revisionWindow)
        m_revisionWindow->bubble()->commit();
}

// Before the project goes: false when the pages are just being made (the closing is tried again by who wanted it)
bool MainWindow::closeRevision()
{
    m_revisionList->commitNote();
    if (m_revisionWindow) {
        if (m_revisionWindow->isMaking())
            return false;
        m_revisionWindow->close();
    }
    return true;
}

void MainWindow::goToRevisionMark(const QString &id, bool takeKeys)
{
    if (!m_project || !m_active)
        return;
    const revision::Mark *m = m_project->revisionMarks()->mark(id);
    if (!m)
        return;
    BinderItem *it = m_project->item(m->document);
    if (!it) {
        showStatusNote(tr("The document of this item is not in the project any more."), 8000);
        return;
    }
    // where the text is shown already (alone or in a Combined Text), only the place is gone to
    auto editorOf = [this, it]() -> TextEditor * {
        if (m_active->mode() == ViewMode::Corkboard || m_active->mode() == ViewMode::Outliner)
            return nullptr;
        const auto all = m_active->textView()->editors();
        for (TextEditor *e : all)
            if (e->item() == it)
                return e;
        return nullptr;
    };
    if (!editorOf()) {
        loadInPane(m_active, {it});
        if (!editorOf() && it->hasText())
            m_active->setViewMode(ViewMode::Single);
        m_updatingUi = true;
        m_binder->select({it}, false);
        m_updatingUi = false;
    }
    // (after what the view does to show the document: it also gives back the place where the writer was)
    QTimer::singleShot(0, this, [this, id, takeKeys, pane = QPointer<EditorPane>(m_active), editorOf] {
        const revision::Mark *m = m_project ? m_project->revisionMarks()->mark(id) : nullptr;
        if (!m || !pane || pane != m_active)
            return;
        TextEditor *e = editorOf();
        if (!e)
            return;
        // the cursor goes to the beginning of the passage and nothing is selected: a key typed by mistake takes no word away
        QTextCursor c(e->document());
        const int last = e->document()->characterCount() - 1;
        c.setPosition(m->title ? 0 : qBound(0, m->at.start, last));
        e->setTextCursor(c);
        pane->textView()->ensureCursorVisible(e);
        if (!m->title && !m->gone)
            e->revealPosition(qBound(0, m->at.end, last));
        e->revealPosition(c.position());
        if (takeKeys)
            e->setFocus();
        if (m->gone)
            showStatusNote(tr("These words are not in the text any more; this is about where they stood."), 8000);
        m_revisionShow->start();
    });
}

// The marks in the text of the editors, while the to-do list is in front
void MainWindow::showRevisionMarks()
{
    const bool on = m_project && m_project->revisionMarksLoaded() && m_revisionList->isVisible();
    // (the paper of the editor may be light while the rest of the window is dark, and the other way round: a project has its own look)
    QHash<QString, QList<TextEditor::RevisionRange>> ranges[2];
    for (const bool dark : {false, true}) {
        if (!on)
            break;
        const QString current = m_revisionList->current();
        const auto all = m_project->revisionMarks()->all();
        for (const revision::Mark &m : all) {
            if (m.title || m.gone || (m.done && !m_revisionList->showDone() && m.id != current))
                continue;
            QColor c = revision::kindColor(m.kind, dark);
            c.setAlpha(m.id == current ? 255 : m.done ? 60 : 130);
            ranges[dark][m.document] << TextEditor::RevisionRange{m.at.start, m.at.end, c};
        }
        // (one order, so that the same marks are the same list; the chosen one last, over the others)
        for (auto &list : ranges[dark])
            std::sort(list.begin(), list.end(), [](const auto &x, const auto &y) {
                return std::make_tuple(x.color.alpha(), x.start, x.end, x.color.rgb()) < std::make_tuple(y.color.alpha(), y.start, y.end, y.color.rgb());
            });
    }
    for (EditorPane *pane : m_panes) {
        if (!pane)
            continue;
        const auto editors = pane->textView()->editors();
        for (TextEditor *e : editors) {
            const bool dark = e->palette().color(QPalette::Base).lightness() < 128;
            e->setRevisionRanges(e->item() ? ranges[dark].value(e->item()->id) : QList<TextEditor::RevisionRange>());
        }
    }
}

} // namespace qb
