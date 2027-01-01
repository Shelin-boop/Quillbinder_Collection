// Writing tools (add-ons with a plugin that implements tools/ToolApi.h):
// their commands in the menus and what the tools ask of the main window.
#include "ui/MainWindow.h"

#include "compile/PluginManager.h"
#include "core/BinderModel.h"
#include "core/Addons.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "import/FileImporter.h"
#include "text/DisplayFormat.h"
#include "text/Styles.h"
#include "text/TextUtil.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/Commands.h"
#include "ui/EditorPane.h"
#include "core/ItemIcons.h"
#include "ui/TextColumnView.h"
#include "ui/Theme.h"
#include "ui/TextEditor.h"
#include "ui/ToolHost.h"
#include "ui/Inspector.h"
#include "ui/ObjectsUi.h"
#include "ui/StoryWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/ToolbarConfig.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextBlock>
#include <QUrl>
#include <QImage>
#include <QJsonArray>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextImageFormat>
#include <QSettings>
#include <QPointer>
#include <QScrollBar>
#include <QToolBar>
#include <QToolButton>

namespace qb {

// item 170 (tool interface 1.5): below
void watchEditorForTools(QObject *parent, QWidget *area, const QList<EditorPane *> &panes);

void MainWindow::createToolActions()
{
    toolhost::Host &host = toolhost::host();
    host.attachTools();
    for (const tools::Command &c : host.allCommands()) {
        auto *ac = new QAction(c.text, this);
        ac->setObjectName(QStringLiteral("tool:") + c.key);
        QString plain = c.text;
        plain.remove(QLatin1Char('&'));
        if (plain.endsWith(QChar(0x2026)))
            plain.chop(1);
        ac->setIconText(plain);
        if (!c.icon.isEmpty())
            ac->setIcon(icons::action(c.icon));
        if (!c.shortcut.isEmpty())
            ac->setShortcut(QKeySequence::fromString(c.shortcut, QKeySequence::PortableText));
        if (!c.toolTip.isEmpty())
            ac->setToolTip(c.toolTip);
        ac->setProperty("qbToolPlace", c.place);
        ac->setProperty("qbToolNeedsProject", c.needsProject);
        const QString key = c.key;
        connect(ac, &QAction::triggered, this, [key] { toolhost::host().runCommand(key); });
        addAction(ac); // shortcuts work while the menu is closed
        a[ac->objectName()] = ac;
        m_toolActions << ac;
    }

    // 0.94.0 (to-do item 59): the places that lead to the add-ons Translation Helper (Translation and Proofreading before 1.5) and Speech Transcription
    // stay in Edit > Writing Tools when that part of the program is switched off or missing: they say so and lead to the Add-on Manager
    struct Missing {
        QString id, key, text, icon, tip;
    };
    QList<Missing> missing;
    missing << Missing{QStringLiteral("translation-proofreading"), QStringLiteral("missingTranslator"), tr("&Translation Helper…"),
                       QStringLiteral(":/icons/translation-helper.svg"),
                       tr("Suggestions for translating between English and German and for the spelling in both (switched off or missing)")};
    missing << Missing{QStringLiteral("speech-transcription"), QStringLiteral("missingSpeech"), tr("&Speech Transcription…"),
                       QStringLiteral("audio-input-microphone"), tr("Turn speech into text (switched off or missing)")};
    for (const Missing &m : missing) {
        bool present = false;
        for (const tools::Command &c : host.allCommands())
            if (c.key.startsWith(m.id + QLatin1Char('.')))
                present = true;
        if (present)
            continue;
        auto *ac = new QAction(m.text, this);
        ac->setObjectName(m.key);
        QString plain = m.text;
        plain.remove(QLatin1Char('&'));
        plain.remove(QChar(0x2026));
        ac->setIconText(plain);
        ac->setIcon(toolIcon(m.icon));
        ac->setToolTip(m.tip);
        ac->setProperty("qbToolPlace", QStringLiteral("edit/writing-tools"));
        const QString id = m.id;
        connect(ac, &QAction::triggered, this, [this, id] { explainMissingAddon(id); });
        addAction(ac);
        a[ac->objectName()] = ac;
        m_toolActions << ac;
    }

    // tool interface 1.1 (0.61): tabs in the inspector, buttons of the main toolbar with a menu
    QList<toolbars::ToolButton> buttons;
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools()) {
        tools::ToolExtension *ext = toolhost::Host::extension(t);
        if (!ext)
            continue;
        for (const tools::InspectorTab &tab : ext->inspectorTabs()) {
            if (!m_inspector)
                break;
            if (QWidget *page = ext->createInspectorTab(tab.key, m_inspector))
                m_inspector->addExtraTab(tab.key, page, toolIcon(tab.icon), tab.toolTip);
        }
        for (const tools::ToolbarButton &b : ext->toolbarButtons()) {
            const QString id = QStringLiteral("tool:") + b.commandKey;
            if (!a.contains(id))
                continue;
            buttons << toolbars::ToolButton{id, b.before};
            if (QMenu *menu = ext->commandMenu(b.commandKey))
                m_toolMenus.insert(b.commandKey, menu);
        }
    }
    toolbars::setToolButtons(buttons);
    // a Tools bar the writer arranged gets each tool button once (as the paragraph buttons in 0.60.4; 0.91.0: the
    // tool buttons stand on the Tools bar, where the main toolbar's right part went)
    AppSettings &s = AppSettings::instance();
    QSettings st;
    QStringList done = st.value(QStringLiteral("toolbars/toolButtonsPlaced")).toStringList();
    const QStringList before = done;
    if (toolbars::placeToolButtonsOnce(s.toolbarTools, done))
        st.setValue(QLatin1String("toolbars/bar-") + toolbars::barKey(toolbars::Bar::Tools), s.toolbarTools);
    if (done != before)
        st.setValue(QStringLiteral("toolbars/toolButtonsPlaced"), done);

    // tool interface 1.5 (item 170): the tools' buttons in the editors' headers, and editorChanged() for the tools: the
    // signals of the panes and of their text, and the size of the editor area (no timer that asks)
    placeEditorButtons();
    watchEditorForTools(this, m_editorArea, {m_panes[0], m_panes[1]});
}

namespace {
// Tells the tools (ToolHost::events, editorChanged) when the editor they draw on changed: the active pane, its document or view,
// its size, its scrolling, the text of its active editor. toolhost::Host joins a burst of these into one signal.
class ToolEditorWatchImpl : public QObject
{
public:
    ToolEditorWatchImpl(QObject *parent, QWidget *area, const QList<EditorPane *> &panes) : QObject(parent)
    {
        auto notify = [] { toolhost::host().notifyEditorChanged(); };
        area->installEventFilter(this);
        connect(&theme::Notifier::instance(), &theme::Notifier::changed, this, notify); // its look (a theme, light or dark)
        for (EditorPane *pane : panes) {
            pane->installEventFilter(this);
            TextColumnView *view = pane->textView();
            // (a document shown anew has new editors; the one the view counts as active is followed also when it never got
            // the focus, as on a tablet: item 170, found by the Android suites)
            auto refollow = [this, view, notify] {
                follow(view, view->activeEditor());
                notify();
            };
            connect(pane, &EditorPane::currentItemChanged, this, refollow);
            connect(pane, &EditorPane::viewChanged, this, refollow);
            connect(pane, &EditorPane::activated, this, notify);
            TextColumnView *tv = pane->textView();
            tv->viewport()->installEventFilter(this);
            connect(tv->verticalScrollBar(), &QScrollBar::valueChanged, this, notify);
            connect(tv, &TextColumnView::activeEditorChanged, this, [this, tv, notify](TextEditor *e) {
                follow(tv, e);
                notify();
            });
            follow(tv, tv->activeEditor());
        }
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        switch (e->type()) {
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::Hide:
        case QEvent::Move:
            toolhost::host().notifyEditorChanged();
            break;
        default:
            break;
        }
        return QObject::eventFilter(o, e);
    }

private:
    // the text of a view's active editor: its changes move what is attached to it
    void follow(TextColumnView *tv, TextEditor *e)
    {
        if (m_doc.value(tv) == (e ? e->document() : nullptr) && e)
            return;
        disconnect(m_text.value(tv));
        m_doc.insert(tv, e ? e->document() : nullptr);
        if (e)
            m_text.insert(tv, connect(e->document(), &QTextDocument::contentsChanged, this,
                                      [] { toolhost::host().notifyEditorChanged(); }));
    }
    QHash<TextColumnView *, QMetaObject::Connection> m_text;
    QHash<TextColumnView *, QPointer<QTextDocument>> m_doc;
};
} // namespace

void watchEditorForTools(QObject *parent, QWidget *area, const QList<EditorPane *> &panes)
{
    new ToolEditorWatchImpl(parent, area, panes);
}

tools::EditorView MainWindow::toolEditorView() const
{
    tools::EditorView v;
    if (!m_project || !m_editorArea || !m_editorArea->isVisible() || !m_active || !m_active->isVisible())
        return v;
    v.area = m_editorArea;
    auto rectIn = [this](QWidget *w) { return QRect(w->mapTo(m_editorArea, QPoint(0, 0)), w->size()); };
    if (QWidget *content = m_active->contentView(); content && content->isVisible())
        v.pane = rectIn(content);
    const ViewMode mode = m_active->mode();
    if (mode != ViewMode::Single && mode != ViewMode::Combined)
        return v;
    TextColumnView *tv = m_active->textView();
    if (!tv->isVisible())
        return v;
    v.text = tv->activeEditor();
    v.viewport = rectIn(tv->viewport());
    if (QWidget *column = tv->findChild<QWidget *>(QStringLiteral("textColumn"))) {
        const QRect c = rectIn(column);
        v.paper = QRect(QPoint(qMax(c.left(), v.viewport.left()), v.viewport.top()),
                        QPoint(qMin(c.right(), v.viewport.right()), v.viewport.bottom()));
    }
    if (mode == ViewMode::Single && !tv->isCombined() && tv->items().size() == 1 && v.text)
        v.documentId = tv->items().constFirst()->id;
    return v;
}

void MainWindow::placeEditorButtons()
{
    for (const QString &key : toolhost::host().editorButtons()) {
        QAction *ac = a.value(QStringLiteral("tool:") + key);
        if (!ac)
            continue;
        for (EditorPane *pane : m_panes)
            pane->addHeaderButton(ac);
    }
}

QIcon MainWindow::toolIcon(const QString &icon)
{
    if (icon.isEmpty())
        return QIcon();
    if (icon.contains(QLatin1Char('/')) && QFileInfo::exists(icon))
        return QIcon(icon);
    return icons::action(icon);
}

void MainWindow::placeToolButtons()
{
    // 0.90.1 (UR-12): the arrow beside Undo and Redo lists the steps
    for (const auto &pair : {qMakePair(QStringLiteral("undo"), m_undoMenu), qMakePair(QStringLiteral("redo"), m_redoMenu)}) {
        QAction *ac = a.value(pair.first);
        if (!ac || !pair.second)
            continue;
        for (QToolBar *bar : m_bars)
            if (bar)
                if (auto *b = qobject_cast<QToolButton *>(bar->widgetForAction(ac))) {
                    b->setMenu(pair.second);
                    b->setPopupMode(QToolButton::MenuButtonPopup);
                    b->setObjectName(pair.first + QStringLiteral("Button"));
                }
    }
    // a tool command with a menu: the arrow beside its buttons opens it (the button itself runs the command)
    for (auto it = m_toolMenus.cbegin(); it != m_toolMenus.cend(); ++it) {
        QAction *ac = a.value(QStringLiteral("tool:") + it.key());
        if (!ac || !it.value())
            continue;
        for (QToolBar *bar : m_bars)
            if (bar)
                if (auto *b = qobject_cast<QToolButton *>(bar->widgetForAction(ac))) {
                    b->setMenu(it.value());
                    b->setPopupMode(QToolButton::MenuButtonPopup);
                    b->setObjectName(QStringLiteral("toolButton:") + it.key());
                }
    }
}

void MainWindow::toolShowInspectorTab(const QString &key)
{
    if (!m_inspector)
        return;
    if (QAction *si = a.value(QStringLiteral("showInspector")); si && !si->isChecked())
        si->trigger();
    m_inspector->showExtraTab(key);
}

void MainWindow::toolSetCommandState(const QString &commandKey, bool checked, const QString &icon, const QString &toolTip)
{
    QAction *ac = a.value(QStringLiteral("tool:") + commandKey);
    if (!ac)
        return;
    if (!ac->property("qbToolIcon").isValid()) { // the command's own look, to go back to
        ac->setProperty("qbToolIcon", QVariant::fromValue(ac->icon()));
        ac->setProperty("qbToolTip", ac->toolTip());
    }
    ac->setCheckable(true);
    ac->setChecked(checked);
    ac->setIcon(icon.isEmpty() ? ac->property("qbToolIcon").value<QIcon>() : toolIcon(icon));
    ac->setToolTip(toolTip.isEmpty() ? ac->property("qbToolTip").toString() : toolTip);
}

// 0.94.0 (to-do item 59): the notice for an add-on that is not there: it says what is the matter and has a button that
// opens the Add-on Manager (Help > Add-ons and Updates > Add-on Manager)
void MainWindow::explainMissingAddon(const QString &addonId)
{
    const bool speech = addonId == QLatin1String("speech-transcription");
    const QString name = speech ? tr("Speech Transcription") : tr("Translation Helper");
    QString state = tr("is missing");
    for (const addons::Installed &in : addons::installedAddons())
        if (in.manifest.id == addonId)
            state = !in.enabled ? tr("is switched off") : in.otherRuntime ? tr("does not fit this program version") : tr("could not be loaded");
    QMessageBox box(QMessageBox::Information, name, tr("The part “%1” %2.").arg(name, state), QMessageBox::Close, this);
    box.setObjectName(QStringLiteral("missingAddonNotice"));
    // 0.100.0 (audit BUILTIN-4): both are parts of the program since 0.100.0 and there is no file to install them from: the way is
    // the switch (when the part is only switched off) and "Repair Parts" in the Add-on Manager
    const QString way = tr("It is a part of the program. Help > Add-ons and Updates > Add-on Manager switches it on and off, and "
                           "\"Repair Parts\" there installs it again when it is missing or damaged.");
    box.setInformativeText(speech ? tr("It turns speech into text.") + QLatin1Char(' ') + way
                                  : tr("It gives suggestions for translating between English and German and for spelling and grammar in both. Its "
                                       "translations are not precise: check each one, which needs a working knowledge of both languages.")
                                        + QLatin1Char(' ') + way);
    QPushButton *manager = box.addButton(tr("Open Add-on Manager"), QMessageBox::ActionRole);
    manager->setObjectName(QStringLiteral("openAddonManager"));
    box.exec();
    if (box.clickedButton() == manager)
        showAddonManager();
}

void MainWindow::toolShowOptions(const QString &toolId)
{
    OptionsDialog::run(this, [toolId](OptionsDialog &dlg) { dlg.showToolSection(toolId); });
}

QList<QAction *> MainWindow::toolActionsAt(const QString &place) const
{
    QList<QAction *> out;
    for (QAction *ac : m_toolActions)
        if (ac->property("qbToolPlace").toString() == place)
            out << ac;
    return out;
}

void MainWindow::fillWritingToolsMenu(QMenu *menu)
{
    const QList<QAction *> list = toolActionsAt(QStringLiteral("edit/writing-tools"));
    for (QAction *ac : list)
        menu->addAction(ac);
    if (list.isEmpty()) {
        QAction *none = menu->addAction(tr("No writing tools installed"));
        none->setEnabled(false);
    }
    // 0.94.0: the Add-on Manager is in Help > Add-ons and Updates (this menu holds the tools only)
}

void MainWindow::updateToolActions()
{
    const bool has = m_project != nullptr;
    for (QAction *ac : m_toolActions)
        if (ac->property("qbToolNeedsProject").toBool())
            ac->setEnabled(has);
}

// ------------------------------------------------------------------ what the tools ask for

QString MainWindow::toolProjectTitle() const
{
    return m_project ? m_project->title() : QString();
}

bool MainWindow::toolCanInsert() const
{
    TextEditor *e = editor();
    return m_project && e && !e->isReadOnly();
}

bool MainWindow::toolInsertText(const QString &text)
{
    TextEditor *e = editor();
    if (!m_project || !e || e->isReadOnly())
        return false;
    QTextCursor c = e->textCursor();
    c.beginEditBlock();
    c.insertText(text); // takes the formatting at the cursor
    c.endEditBlock();
    e->setTextCursor(c);
    return true;
}

QString MainWindow::toolSelectedText() const
{
    TextEditor *e = editor();
    if (!e)
        return QString();
    QString s = e->textCursor().selectedText();
    s.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    s.replace(QChar::LineSeparator, QLatin1Char('\n'));
    return s;
}

static QString folderPath(const BinderItem *it)
{
    QStringList parts;
    for (const BinderItem *p = it->parent; p && p->parent; p = p->parent)
        parts.prepend(p->title);
    return parts.join(QStringLiteral(" / "));
}

QList<tools::TextDocument> MainWindow::toolDocuments(tools::Scope scope) const
{
    QList<tools::TextDocument> out;
    if (!m_project)
        return out;
    if (scope == tools::Scope::Selection) {
        const QString sel = toolSelectedText();
        if (!sel.isEmpty()) {
            tools::TextDocument d;
            d.title = tr("Selected text");
            d.text = sel;
            out << d;
        }
        return out;
    }
    QList<BinderItem *> items;
    auto addTree = [&items](BinderItem *top) {
        top->forEach([&items](BinderItem *it) {
            if (!items.contains(it))
                items << it;
        });
    };
    switch (scope) {
    case tools::Scope::Document:
        // what the editor shows; a folder on the corkboard or in the outliner
        // counts with the documents inside it, as in combined text
        if (m_active)
            for (BinderItem *it : m_active->items())
                addTree(it);
        break;
    case tools::Scope::BinderSelection:
        for (BinderItem *it : m_binder->selectedItems())
            addTree(it);
        break;
    case tools::Scope::Draft:
        m_project->draft()->forEach([&items](BinderItem *it) {
            if (it->includeInCompile)
                items << it;
        });
        break;
    case tools::Scope::Project:
        for (BinderItem *top : m_project->root()->children)
            if (top != m_project->trash())
                addTree(top);
        break;
    case tools::Scope::DraftAll: // 1.6 (0.108.0, item 360): the Draft, marked for compile or not
        m_project->draft()->forEach([&items](BinderItem *it) { items << it; });
        break;
    case tools::Scope::Selection:
        break;
    }
    for (BinderItem *it : items) {
        if (!it->hasText() || m_project->isInTrash(it))
            continue;
        tools::TextDocument d;
        d.text = m_project->docs()->plainText(it->id);
        if (it->isContainer() && d.text.trimmed().isEmpty())
            continue; // folders without text of their own (the Draft folder itself)
        d.id = it->id;
        d.title = it->title;
        d.path = folderPath(it);
        d.inDraft = m_project->isInDraft(it);
        out << d;
    }
    return out;
}

tools::TextDocument MainWindow::toolDocument(const QString &id) const
{
    tools::TextDocument d;
    BinderItem *it = m_project && !id.isEmpty() ? m_project->item(id) : nullptr;
    if (!it || !it->hasText() || m_project->isInTrash(it))
        return d;
    d.text = m_project->docs()->plainText(it->id);
    if (it->isContainer() && d.text.trimmed().isEmpty())
        return tools::TextDocument();
    d.id = it->id;
    d.title = it->title;
    d.path = folderPath(it);
    d.inDraft = m_project->isInDraft(it);
    return d;
}

void MainWindow::toolShowDocument(const QString &id)
{
    BinderItem *it = m_project ? m_project->item(id) : nullptr;
    if (!it)
        return;
    m_binder->select({it}, false);
    loadInPane(m_active, {it});
    raise();
    activateWindow();
}

void MainWindow::openStoryWindow(int view)
{
    if (!m_project)
        return;
    const bool fresh = !story::StoryWindow::existing(m_project.get());
    const BinderItem *now = m_active ? m_active->currentItem() : nullptr;
    story::StoryWindow *w = story::StoryWindow::open(m_project.get(), story::StoryWindow::Tab(qBound(0, view, 2)), now ? now->id : QString(), this);
    if (!w || !fresh)
        return;
    connect(w, &story::StoryWindow::openDocumentRequested, this, &MainWindow::toolShowDocument);
    connect(w, &story::StoryWindow::openPassageRequested, this, &MainWindow::showPassage);
    connect(w, &story::StoryWindow::openObjectRequested, this, [this](const QString &id) {
        if (m_project)
            if (ObjectsWindow *ow = ObjectsWindow::open(m_project.get(), id, this))
                shareShortcuts(ow);
    });
}

void MainWindow::showPassage(const QString &id, const QString &words, int nth)
{
    toolShowDocument(id);
    TextEditor *e = m_active ? editor() : nullptr;
    if (!e || words.isEmpty())
        return;
    const auto find = [&](int from, int *count) {
        QTextCursor c(e->document());
        QTextCursor last;
        for (c = e->document()->find(words, from, QTextDocument::FindCaseSensitively); !c.isNull(); c = e->document()->find(words, c, QTextDocument::FindCaseSensitively)) {
            last = c;
            if ((*count)++ >= nth)
                break;
        }
        return last;
    };
    int count = 0;
    const QTextCursor at = find(0, &count); // (the text changed since: the last one there is)
    if (at.isNull())
        return;
    e->setTextCursor(at);
    e->ensureCursorVisible();
    e->setFocus();
}

void MainWindow::toolSearch(const QString &text)
{
    if (!m_project || text.isEmpty())
        return;
    SearchQuery q;
    q.text = text;
    q.exactPhrase = true;
    q.wholeWord = true;
    m_binder->show();
    m_binder->showSearch(false);
    m_binder->runSearch(q);
    raise();
    activateWindow();
}

bool MainWindow::showIfOpen(const QString &path)
{
    if (!m_project || path.isEmpty())
        return false;
    auto canon = [](const QString &p) {
        const QFileInfo fi(p);
        const QString c = fi.canonicalFilePath();
        return c.isEmpty() ? fi.absoluteFilePath() : c;
    };
    const QString want = canon(path);
    QStringList mine = {canon(m_project->indexPath()), canon(m_project->folderPath())};
    if (!m_project->scrivenerPath.isEmpty()) {
        mine << canon(m_project->scrivenerPath);
        // the .scrivx inside the .scriv folder names the same project
        if (want.endsWith(QLatin1String(".scrivx"), Qt::CaseInsensitive))
            mine << canon(QFileInfo(path).absolutePath());
    }
    if (!mine.contains(want) && !(want.endsWith(QLatin1String(".scrivx"), Qt::CaseInsensitive) && mine.contains(canon(QFileInfo(path).absolutePath()))))
        return false;
    if (isMinimized())
        showNormal();
    show();
    raise();
    activateWindow();
    return true;
}

QJsonObject MainWindow::toolProjectInfo() const
{
    QJsonObject o;
    if (!m_project)
        return o;
    std::function<QJsonArray(const BinderItem *)> tree = [&](const BinderItem *parent) {
        QJsonArray arr;
        for (const BinderItem *it : parent->children) {
            if (it == m_project->trash())
                continue;
            QJsonObject n{{QStringLiteral("id"), it->id},
                          {QStringLiteral("title"), it->title},
                          {QStringLiteral("folder"), it->isFolder()},
                          {QStringLiteral("text"), it->hasText()}};
            if (!it->children.isEmpty())
                n.insert(QStringLiteral("children"), tree(it));
            arr.append(n);
        }
        return arr;
    };
    o.insert(QStringLiteral("title"), m_project->title());
    o.insert(QStringLiteral("file"), m_project->displayFile());
    o.insert(QStringLiteral("binder"), tree(m_project->root()));
    return o;
}

// An HTML note (scratch pad): paragraphs with their headings and semantic
// formatting (as the importer keeps them) and the pictures, which are copied
// into the document's folder. Inserted at the cursor.
static void insertHtmlNote(Project *p, BinderItem *target, QTextDocument *doc, QTextCursor &c, const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return;
    QTextDocument tmp;
    const QString dir = QFileInfo(file).absolutePath() + QLatin1Char('/');
    tmp.setBaseUrl(QUrl::fromLocalFile(dir));
    tmp.setHtml(QString::fromUtf8(f.readAll()));
    const Formatting &fm = p->formatting;
    bool first = true;
    for (QTextBlock b = tmp.begin(); b.isValid(); b = b.next()) {
        QString style;
        if (b.blockFormat().headingLevel() > 0)
            style = styles::forHeadingLevel(b.blockFormat().headingLevel());
        if (!first)
            c.insertBlock(display::blockFormatFor(fm, style), display::charFormatFor(fm, style));
        else
            c.setBlockFormat(display::blockFormatFor(fm, style));
        first = false;
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextFragment fr = it.fragment();
            if (fr.charFormat().isImageFormat()) {
                const QTextImageFormat src = fr.charFormat().toImageFormat();
                QString name = src.name();
                if (name.startsWith(QLatin1String("file:")))
                    name = QUrl(name).toLocalFile();
                else if (QFileInfo(name).isRelative())
                    name = dir + name;
                const QImage img(name);
                if (img.isNull())
                    continue;
                const QString rel = p->docs()->importImage(target->id, img);
                doc->addResource(QTextDocument::ImageResource, QUrl(rel), img);
                QTextImageFormat imf;
                imf.setName(rel);
                const int w = src.width() > 0 ? int(src.width()) : img.width();
                if (w > 600 || src.width() > 0) {
                    const int shown = qMin(w, 600);
                    imf.setWidth(shown);
                    imf.setHeight(img.height() * double(shown) / img.width());
                }
                c.insertImage(imf);
            } else {
                c.insertText(fr.text(), display::semanticCharFormat(fr.charFormat()));
            }
        }
    }
}

bool MainWindow::receiveFromTool(const tools::SendRequest &r, QString *error)
{
    auto fail = [error](const QString &msg) {
        if (error)
            *error = msg;
        return false;
    };
    if (!m_project)
        return fail(tr("No project is open."));
    if (!QFileInfo::exists(r.file))
        return fail(tr("The file to send does not exist: %1").arg(r.file));
    const importer::FileKind kind = importer::classify(r.file);
    const QString suffix = QFileInfo(r.file).suffix().toLower();
    const bool isHtml = suffix == QLatin1String("html") || suffix == QLatin1String("htm");

    if (r.mode == QLatin1String("append")) {
        BinderItem *target = m_project->item(r.targetId);
        if (!target || !target->hasText() || m_project->isInTrash(target))
            return fail(tr("The document to add to is not a text document of the project (any more)."));
        QTextDocument *doc = m_project->docs()->text(target->id);
        if (!doc)
            return fail(tr("The document could not be opened."));
        QTextCursor c(doc);
        c.movePosition(QTextCursor::End);
        c.beginEditBlock();
        // File > Options > General > Separators (0.21); an empty text gets no separator
        if (!doc->toPlainText().trimmed().isEmpty() || doc->blockCount() > 1)
            display::insertSeparator(c, AppSettings::instance().sepScratch, AppSettings::instance().sepScratchCustom,
                                     m_project->formatting);
        if (isHtml) {
            insertHtmlNote(m_project.get(), target, doc, c, r.file);
        } else if (kind == importer::FileKind::Image) {
            QImage img(r.file);
            if (img.isNull()) {
                c.endEditBlock();
                return fail(tr("The picture could not be read."));
            }
            const QString rel = m_project->docs()->importImage(target->id, img);
            doc->addResource(QTextDocument::ImageResource, QUrl(rel), img);
            QTextImageFormat imf;
            imf.setName(rel);
            if (img.width() > 600) {
                imf.setWidth(600);
                imf.setHeight(img.height() * 600.0 / img.width());
            }
            c.insertImage(imf);
        } else {
            QTextDocument incoming;
            QString err;
            if (!importer::readTextFile(r.file, &incoming, m_project->formatting,
                                        m_project->storage == StorageFormat::Rtf, &err)) {
                c.endEditBlock();
                return fail(err.isEmpty() ? tr("The text could not be read.") : err);
            }
            c.insertFragment(QTextDocumentFragment(&incoming));
        }
        c.endEditBlock();
        m_project->docs()->recount(target->id);
        m_project->notifyItemChanged(target);
        return true;
    }

    BinderItem *parent = r.targetId.isEmpty() ? m_project->research() : m_project->item(r.targetId);
    if (!parent || m_project->isInTrash(parent))
        parent = m_project->research();
    if (isHtml) {
        // a note with formatting and pictures: a new text document filled like "append"
        BinderItem *item = m_project->model()->createItem(parent, -1, ItemType::Text,
                                                          r.title.trimmed().isEmpty() ? QFileInfo(r.file).completeBaseName() : r.title.trimmed());
        if (!item)
            return fail(tr("The document could not be created."));
        QTextDocument *doc = m_project->docs()->text(item->id);
        QTextCursor c(doc);
        c.beginEditBlock();
        insertHtmlNote(m_project.get(), item, doc, c, r.file);
        c.endEditBlock();
        m_project->docs()->recount(item->id);
        m_project->notifyItemChanged(item);
        m_project->markIndexDirty();
        return true;
    }
    if (m_project->isInDraft(parent) && kind != importer::FileKind::Text)
        return fail(tr("The Draft folder takes text only; choose a folder outside the Draft for pictures and files."));
    QStringList warnings;
    const auto items = importer::importFiles(m_project.get(), {r.file}, parent, -1, &warnings);
    if (items.isEmpty())
        return fail(warnings.isEmpty() ? tr("The note could not be imported.") : warnings.join(QLatin1Char('\n')));
    if (!r.title.trimmed().isEmpty()) {
        items.first()->title = r.title.trimmed();
        m_project->notifyItemChanged(items.first());
    }
    m_project->markIndexDirty();
    return true;
}

} // namespace qb
