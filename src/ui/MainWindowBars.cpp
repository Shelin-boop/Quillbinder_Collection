// Menus, toolbars, window layouts and the lists of commands that change
// with the project (styles) or the data folder (layouts).
#include "ui/ThemePicker.h"
#include "ui/MainWindow.h"
#include "ui/handwriting/HandwritingController.h"
#include "ui/ReadAloudController.h"
#include "ui/UndoNames.h"
#include "core/Backup.h"
#include "core/Portable.h"
#include "core/Project.h"
#include "ui/AppSettings.h"
#include "ui/MenuClear.h"
#include "ui/LinkOpen.h"
#include "ui/ProjectLook.h"
#include "ui/QuickSearchKeys.h"
#include "ui/FocusLine.h"
#include "ui/SideBar.h"
#include <QSettings>
#include <QMimeData>
#include "ui/QuickRef.h"
#include "ui/DragDrop.h"
#include "AppInfo.h"
#include "core/BinderModel.h"
#include "core/ItemIcons.h"
#include "core/Search.h"
#include "text/Styles.h"
#include "ui/AppSettings.h"
#include "text/DirectFormat.h"
#include "ui/BinderPanel.h"
#include "ui/Commands.h"
#include "ui/Corkboard.h"
#include "ui/Inspector.h"
#include "ui/Layouts.h"
#include "ui/Outliner.h"
#include "ui/TargetLineEdit.h"
#include "ui/ProjectSettingsDialog.h"
#include "ui/TextColumnView.h"
#include "ui/StyleList.h"
#include "ui/TextEditor.h"
#include "ui/ThemeDialogs.h"
#include "ui/BarDock.h"
#include "ui/GripBar.h"
#include "ui/TurnedBox.h"
#include "ui/LiveSyncUi.h"
#include "ui/ToolbarConfig.h"
#include "ui/Windows.h"

#include <QActionGroup>
#include <QInputDialog>
#include <QApplication>
#include <QCursor>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QAbstractItemView>
#include <QMouseEvent>
#include <QStyle>
#include <QAction>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QSet>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <cmath>
#include <functional>
#include <tuple>

namespace qb {

namespace {
// Results navigate to documents. They must never replace the query with a document title.
class SearchCompleter final : public QCompleter
{
public:
    using QCompleter::QCompleter;
    std::function<void()> reopen;
    QString pathFromIndex(const QModelIndex &) const override
    {
        auto *field = qobject_cast<QLineEdit *>(widget());
        return field ? field->text() : QString();
    }
protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == widget() && event->type() == QEvent::MouseButtonRelease
            && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
            auto *field = qobject_cast<QLineEdit *>(object);
            if (field && !field->text().trimmed().isEmpty() && reopen)
                reopen();
        }
        return QCompleter::eventFilter(object, event);
    }
};
} // namespace

// ------------------------------------------------------------------ menus

namespace {

// Position of the letter after a single '&' (Alt+letter in a menu), or -1
int mnemonicPos(const QString &t)
{
    for (int i = 0; i + 1 < t.size(); ++i)
        if (t.at(i) == QLatin1Char('&')) {
            if (t.at(i + 1) == QLatin1Char('&')) {
                ++i;
                continue;
            }
            return i + 1;
        }
    return -1;
}

QString unescapeMnemonic(const QString &t)
{
    QString out;
    for (int i = 0; i < t.size(); ++i) {
        if (t.at(i) == QLatin1Char('&')) {
            if (i + 1 < t.size() && t.at(i + 1) == QLatin1Char('&'))
                ++i;
            else
                continue;
        }
        out += t.at(i);
    }
    return out;
}

// Two entries of one menu with the same Alt letter only select each other in
// turn; the later entry gets a free letter of its text (a word start first).
// Entries without a letter (names of documents, styles, files) stay as they are.
// Hidden entries count too: they may show later.
void fixMnemonics(QMenu *m)
{
    QSet<QChar> used;
    QList<QAction *> clashing;
    for (QAction *a : m->actions()) {
        if (a->isSeparator())
            continue;
        const QString text = a->text();
        const int tab = int(text.indexOf(QLatin1Char('\t')));
        const QString main = tab < 0 ? text : text.left(tab);
        const int p = mnemonicPos(main);
        if (p < 0) {
            // 0.99.0: a command without a letter gets one (a command has an object name; names with ":" are data lists
            // such as styles, and the names of documents, files and themes have none), and so do the Label and Status
            // menus, whose titles come from the project
            const QString name = a->objectName();
            const bool command = (!name.isEmpty() && !name.contains(QLatin1Char(':')) && !name.startsWith(QLatin1String("qb"))) ||
                                 a->property("qbWantsMnemonic").toBool();
            if (command && !main.trimmed().isEmpty())
                clashing << a;
            continue;
        }
        const QChar c = main.at(p).toLower();
        if (used.contains(c))
            clashing << a;
        else
            used.insert(c);
    }
    for (QAction *a : clashing) {
        const QString text = a->text();
        const int tab = int(text.indexOf(QLatin1Char('\t')));
        const QString main = tab < 0 ? text : text.left(tab);
        const QString rest = tab < 0 ? QString() : text.mid(tab);
        const QString label = unescapeMnemonic(main);
        int best = -1;
        // (0.95.0: pass 2 takes a letter of any script: Russian names have no ASCII letter)
        for (int pass = 0; pass < 3 && best < 0; ++pass)
            for (int i = 0; i < label.size(); ++i) {
                const QChar c = label.at(i);
                if (!c.isLetterOrNumber() || (pass < 2 && c.unicode() > 127) || used.contains(c.toLower()))
                    continue;
                if (pass == 0 && i > 0 && label.at(i - 1).isLetterOrNumber())
                    continue;
                best = i;
                break;
            }
        QString fixed;
        for (int i = 0; i < label.size(); ++i) {
            if (i == best)
                fixed += QLatin1Char('&');
            fixed += label.at(i) == QLatin1Char('&') ? QStringLiteral("&&") : QString(label.at(i));
        }
        if (best >= 0)
            used.insert(label.at(best).toLower());
        fixed += rest;
        if (fixed != text) {
            // 0.99.0: the text as it was written in the source, for the menu audit (tests/m13_tests.cpp: no clash before this fix)
            // (a text that this function wrote last keeps the source text it came from)
            if (a->property("qbMnemonicFixed").toString() != text)
                a->setProperty("qbMnemonicFrom", text);
            a->setProperty("qbMnemonicFixed", fixed);
            a->setText(fixed);
        }
    }
}

// Every menu (and its sub-menus, also those made when it opens) is checked
// each time it opens, after the entries of the moment are in.
void watchMnemonics(QMenu *m)
{
    if (!m || m->property("qbMnemonics").toBool())
        return;
    m->setProperty("qbMnemonics", true);
    auto run = [m] {
        fixMnemonics(m);
        for (QAction *a : m->actions())
            if (a->menu())
                watchMnemonics(a->menu());
    };
    QObject::connect(m, &QMenu::aboutToShow, m, run);
    // lists filled by a later aboutToShow handler of their own
    QObject::connect(m, &QMenu::aboutToShow, m, [m] { QTimer::singleShot(0, m, [m] { fixMnemonics(m); }); });
    run();
}

} // namespace

QAction *MainWindow::menuAlias(QMenu *menu, const QString &key, const QString &text)
{
    QAction *original = a.value(key);
    auto *alias = new QAction(menu);
    alias->setProperty("qbAliasOf", QVariant::fromValue<QObject *>(original));
    auto sync = [alias, original, text] {
        const QString shortcut = original->shortcut().toString(QKeySequence::NativeText);
        alias->setText(shortcut.isEmpty() ? text : text + QLatin1Char('\t') + shortcut);
        alias->setIcon(original->icon());
        alias->setEnabled(original->isEnabled());
        alias->setVisible(original->isVisible());
        alias->setCheckable(original->isCheckable());
        alias->setChecked(original->isChecked());
    };
    sync();
    connect(original, &QAction::changed, alias, sync);
    connect(alias, &QAction::triggered, original, &QAction::trigger);
    menu->addAction(alias);
    return alias;
}

void MainWindow::createMenus()
{
    QMenuBar *mb = menuBar();
    // "" = separator
    auto add = [this](QMenu *m, std::initializer_list<const char *> keys) {
        for (const char *k : keys) {
            if (!*k)
                m->addSeparator();
            else
                m->addAction(a[QLatin1String(k)]);
        }
    };

    // ---- File
    QMenu *file = mb->addMenu(tr("&File"));
    add(file, {"newProject", "openProject"});
    m_recentMenu = file->addMenu(icons::action(QStringLiteral("document-open-recent")), tr("Open &Recent"));
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::rebuildRecentMenu);
    add(file, {"closeProject", "", "save", "saveAs", "saveTemplate"});
    QMenu *bk = file->addMenu(tr("&Back Up"));
    add(bk, {"backupNow", "backupTo", "", "restoreBackup", "moveOldBackups", "showBackups"});
    // 0.93.0: "Move Old Backups" is on only while the project's folder of 0.70.0 to 0.90.4 holds backups
    connect(bk, &QMenu::aboutToShow, this, [this] {
        const AppSettings &s = AppSettings::instance();
        const bool can = m_project && (!portable::active() || !s.backupDir.trimmed().isEmpty())
                         && !backup::formerBackupsFor(m_project.get(), s.backupDir.trimmed()).isEmpty();
        a[QStringLiteral("moveOldBackups")]->setEnabled(can);
    });
    file->addSeparator();
    QMenu *imp = file->addMenu(icons::action(QStringLiteral("document-import")), tr("&Import"));
    menuAlias(imp, QStringLiteral("importFiles"), tr("&Files…"));
    menuAlias(imp, QStringLiteral("importWebPage"), tr("&Web Page…"));
    add(imp, {"importSplit"});
    menuAlias(imp, QStringLiteral("importScrivener"), tr("&Scrivener Project…"));
    QMenu *exp = file->addMenu(icons::action(QStringLiteral("document-export")), tr("&Export"));
    menuAlias(exp, QStringLiteral("exportFiles"), tr("&Files…"));
    menuAlias(exp, QStringLiteral("saveCopyScrivener"), tr("&Scrivener Project…"));
    menuAlias(exp, QStringLiteral("saveCopyQuillbinder"), tr("&%1 Project…").arg(QStringLiteral(QB_APP_NAME)));
    QMenu *cmp = file->addMenu(tr("Compare an&d Transfer"));
    cmp->setObjectName(QStringLiteral("compareMenu"));
    add(cmp, {"compareFile", "", "compareByChapter", "compareStepByStep"});
    add(file, {"compile", "", "printSettings", "printPreview", "print", "", "showProjectFolder", "convertFile", "",
               "options", "", "quit"});

    // ---- Edit
    QMenu *edit = mb->addMenu(tr("&Edit"));
    // 0.99.0: "Select Annotation or Note" stands right after Select All (the submenu "Select" had one entry)
    add(edit, {"undo", "redo", "", "cut", "copy", "paste", "pastePlain", "pasteKeep", "", "selectAll", "selectAnnotation"});
    connect(edit, &QMenu::aboutToShow, this, &MainWindow::updateUndoNames); // 0.90.1: the names of the steps (UR-12)
    edit->addSeparator();
    QMenu *find = edit->addMenu(icons::action(QStringLiteral("edit-find")), tr("F&ind"));
    add(find, {"find", "replace", "findNext", "findPrev", "useSelectionForFind", "", "projectSearch", "projectReplace", "",
               "findFormat", "findFormatNext", "findFormatPrev"});
    QMenu *move = edit->addMenu(tr("&Move"));
    add(move, {"moveUp", "moveDown", "moveLeft", "moveRight"});
    move->setToolTipsVisible(true); // 0.99.0: "Out of the folder", "Into the item above"
    // commands of the writing tools (add-ons); the menu is there without them as well
    QMenu *writing = edit->addMenu(icons::action(QStringLiteral("tools-wizard")), tr("&Writing Tools"));
    writing->setObjectName(QStringLiteral("writingToolsMenu"));
    fillWritingToolsMenu(writing);

    // ---- Insert
    QMenu *insert = mb->addMenu(tr("&Insert"));
    insert->setProperty("qbNeedsProject", true);
    add(insert, {"image", "insertTable", "", "docLink", "objectLink", "hyperlink", "", "comment", "footnote", "annotation", "inlineFootnote"});
    for (QAction *ac : toolActionsAt(QStringLiteral("insert"))) // item 170 (tool interface 1.5): Sticky Note...
        insert->addAction(ac);
    insert->addSeparator();
    menuAlias(insert, QStringLiteral("mediaTimestamp"), tr("Insert &Media Timestamp"));
    insert->addSeparator();
    QMenu *autoNum = insert->addMenu(tr("Auto &Number"));
    const QList<QPair<QString, QString>> numbers = {{tr("1, 2, 3 …"), QStringLiteral("<$n>")},
                                                    {tr("one, two, three …"), QStringLiteral("<$w>")},
                                                    {tr("One, Two, Three …"), QStringLiteral("<$W>")},
                                                    {tr("I, II, III …"), QStringLiteral("<$R>")},
                                                    {tr("i, ii, iii …"), QStringLiteral("<$r>")},
                                                    {tr("a, b, c …"), QStringLiteral("<$l>")},
                                                    {tr("A, B, C …"), QStringLiteral("<$L>")}};
    for (const auto &n : numbers) {
        const QString tag = n.second;
        autoNum->addAction(n.first + QStringLiteral("   ") + tag, this, [this, tag] {
            if (TextEditor *e = editor())
                e->insertPlainText(tag);
        });
    }
    QMenu *ph = insert->addMenu(tr("Plac&eholders"));
    const QList<QPair<QString, QString>> placeholders = {{tr("Project title"), QStringLiteral("<$projecttitle>")},
                                                         {tr("Author"), QStringLiteral("<$author>")},
                                                         {tr("Author's last name"), QStringLiteral("<$surname>")},
                                                         {tr("Word count (rounded to 100)"), QStringLiteral("<$wc100>")},
                                                         {tr("Compile date"), QStringLiteral("<$date>")}};
    for (const auto &n : placeholders) {
        const QString tag = n.second;
        ph->addAction(n.first + QStringLiteral("   ") + tag, this, [this, tag] {
            if (TextEditor *e = editor())
                e->insertPlainText(tag);
        });
    }
    QMenu *chars = insert->addMenu(tr("&Special Characters"));
    for (const auto &c : {qMakePair(tr("Em dash —"), QString(QChar(0x2014))), qMakePair(tr("En dash –"), QString(QChar(0x2013))),
                          qMakePair(tr("Ellipsis …"), QString(QChar(0x2026))), qMakePair(tr("Non-breaking space"), QString(QChar(0x00A0))),
                          qMakePair(tr("Section sign §"), QString(QChar(0x00A7))), qMakePair(tr("Bullet •"), QString(QChar(0x2022)))}) {
        const QString s = c.second;
        chars->addAction(c.first, this, [this, s] {
            if (TextEditor *e = editor())
                e->insertPlainText(s);
        });
    }
    add(insert, {"", "insertDate", "insertTime"});

    // ---- View
    QMenu *view = mb->addMenu(tr("&View"));
    add(view, {"viewText", "viewCork", "viewOutline", ""});
    QMenu *layout = view->addMenu(tr("&Split Editor")); // 0.94.0: "Layout" is the name of the one menu below
    add(layout, {"noSplit", "splitH", "splitV"});
    // 0.93.0: where the binder, the editor and the inspector sit, by the window's shape. 0.94.0: also the saved layouts
    // (before: Window > Layouts); filled by rebuildLayoutActions()
    m_layoutMenu = view->addMenu(icons::action(QStringLiteral("view-split-left-right")), tr("La&yout"));
    m_layoutMenu->setObjectName(QStringLiteral("paneLayoutMenu"));
    rebuildLayoutActions(); // (the commands are in the menu before the list of commands is made; made again after the toolbars)
    add(view, {"", "showBinder", "showCollections", "showInspector", "binderScrivenerKeys"});
    for (QAction *ac : toolActionsAt(QStringLiteral("view"))) // item 170 (tool interface 1.5): Show Sticky Notes
        view->addAction(ac);
    view->addSeparator();
    QMenu *bars = view->addMenu(tr("Tool&bars"));
    m_barsMenuBar = bars;
    // 0.99.0 (P13): grouped by the row they belong to; Show Toolbar with its bars, Show Format Bar with its bars, then the
    // icon bar and the labels bar; the Toolbar Size submenu (item 116) after the switches, before Reset Toolbar Places
    add(bars, {"showToolbar", "showBarMain", "showBarThemes", "showBarProfiles", "showBarSearch", "showBarTools", "showBarReadAloud", "",
               "showFormatBar", "showBarStyle", "showBarCharacter", "showBarParagraph", "", "showIconBar", "showBarLabels", "showBarStatus", ""});
    bars->addAction(m_toolbarSizeMenu->menuAction()); // 0.99.0: Small, Normal, Large for every bar
    bars->addAction(m_handwriting->showButtonAction()); // 0.99.0 (item 112): the handwriting button is off by default
    add(bars, {"resetToolbarPlaces", "", "customizeToolbars", "customizeIconBar"});
    QMenu *themes = view->addMenu(tr("&Themes")); // 0.94.0: before, under Window;
    themes->setObjectName(QStringLiteral("themeMenu"));
    // filled when opened: add-ons and the theme list can add and remove themes at any time
    auto fillThemes = [this, themes] {
        themes->clear();
        theme::Kind last = theme::Kind::BuiltIn;
        for (const theme::Entry &entry : theme::available()) {
            if (entry.kind != last)
                themes->addSeparator();
            last = entry.kind;
            QAction *ta = themes->addAction(entry.name);
            ta->setCheckable(true);
            ta->setChecked(look::active().theme == entry.id); // the open project's theme (0.40.2)
            const QString id = entry.id;
            connect(ta, &QAction::triggered, this, [this, id] { themeui::choose(this, id); });
        }
        themes->addSeparator();
        for (const char *k : {"themeSave", "themeImport", "themeManage", "themeCustomize"})
            themes->addAction(a[QLatin1String(k)]);
    };
    fillThemes();
    connect(themes, &QMenu::aboutToShow, this, fillThemes);
    // 0.95.0 (item 95): the profiles, filled when opened
    QMenu *profilesMenu = view->addMenu(tr("&Profiles"));
    profilesMenu->setObjectName(QStringLiteral("profileMenu"));
    connect(profilesMenu, &QMenu::aboutToShow, this, [this, profilesMenu] { fillProfilesMenu(profilesMenu); });
    fillProfilesMenu(profilesMenu);
    QMenu *te = view->addMenu(tr("Te&xt Editing"));
    add(te, {"pageView", "pageSetup", "", "showRuler", "showFormatBar", "showInvisibles", "typewriter", "scrivTitles", "fixedWidth"});
    QMenu *cork = view->addMenu(tr("Cor&kboard Options"));
    add(cork, {"stamps", "", "corkFreeform", "corkLabels", "corkCommit", "", "selectionAffectsOther", "selectionAffectsCopyholder"});
    QMenu *outl = view->addMenu(tr("Out&liner Options"));
    outl->setObjectName(QStringLiteral("outlinerOptionsMenu"));
    auto fillOutlinerMenu = [this, outl] {
        outl->clear();
        outl->addAction(a[QStringLiteral("outlinerSynopsis")]);
        outl->addAction(a[QStringLiteral("selectionAffectsOther")]);
        outl->addAction(a[QStringLiteral("selectionAffectsCopyholder")]);
        outl->addSeparator();
        if (m_project && m_active && m_active->mode() == ViewMode::Outliner)
            m_active->outliner()->fillColumnMenu(outl, false);
        else
            outl->addAction(tr("The columns are listed here while an outliner is shown"))->setEnabled(false);
    };
    fillOutlinerMenu();
    connect(outl, &QMenu::aboutToShow, this, fillOutlinerMenu);
    QMenu *labelIn = view->addMenu(tr("&Use Label Color In"));
    menuAlias(labelIn, QStringLiteral("labelBinder"), tr("&Binder"));
    menuAlias(labelIn, QStringLiteral("labelIcons"), tr("I&cons"));
    menuAlias(labelIn, QStringLiteral("tintCards"), tr("&Index Cards"));
    add(view, {"", "zoomIn", "zoomOut", "zoomReset", "zoomInspectorPerTab", "", "composition", "fullScreen", ""});
    // 0.99.0 (item 122): the small interface; on Android the choice Full, Small or Automatic (the other systems: a check item)
    add(view, {"smallInterface"});

    // ---- Navigate
    QMenu *nav = mb->addMenu(tr("&Navigate"));
    nav->setProperty("qbNeedsProject", true);
    add(nav, {"back", "forward"});
    // the documents the active editor has shown; the nearest steps first
    for (bool back : {true, false}) {
        QMenu *hist = nav->addMenu(back ? tr("Back &To") : tr("For&ward To"));
        hist->setObjectName(back ? QStringLiteral("historyBackMenu") : QStringLiteral("historyForwardMenu"));
        hist->addAction(QString()); // placeholder so the empty menu can open
        connect(hist, &QMenu::aboutToShow, this, [this, hist, back] {
            if (m_active && m_project)
                m_active->fillHistoryMenu(hist, back);
            else {
                hist->clear();
                hist->addAction(tr("No project is open"))->setEnabled(false);
            }
        });
    }
    add(nav, {"", "prevDoc", "nextDoc", "enclosingGroup"});
    QMenu *goTo = nav->addMenu(icons::action(QStringLiteral("go-jump")), tr("&Go To"));
    goTo->setObjectName(QStringLiteral("goToMenu"));
    goTo->addAction(QString()); // placeholder so the empty menu can open
    connect(goTo, &QMenu::aboutToShow, this, [this, goTo] { fillGoToMenu(goTo); });
    nav->addSeparator();
    QMenu *open = nav->addMenu(tr("&Open"));
    menuAlias(open, QStringLiteral("openInEditor"), tr("In &Editor"));
    menuAlias(open, QStringLiteral("openOther"), tr("In &Other Editor"));
    menuAlias(open, QStringLiteral("openCopyholder"), tr("In &Copyholder"));
    menuAlias(open, QStringLiteral("quickRef"), tr("As &Quick Reference"));
    QMenu *openQr = nav->addMenu(icons::action(QStringLiteral("window-new")), tr("Open &Quick Reference"));
    openQr->setObjectName(QStringLiteral("openQuickRefMenu"));
    openQr->addAction(QString()); // placeholder so the empty menu can open
    connect(openQr, &QMenu::aboutToShow, this, [this, openQr] {
        clearMenu(openQr);
        if (!m_project) {
            openQr->addAction(tr("No project is open"))->setEnabled(false);
            return;
        }
        // the binder as nested menus; a group opens itself through its first entry
        std::function<void(QMenu *, BinderItem *)> fill = [&](QMenu *menu, BinderItem *parent) {
            for (BinderItem *it : parent->children) {
                if (it == m_project->trash())
                    continue;
                const QString title = QString(it->title).replace(QLatin1Char('&'), QLatin1String("&&"));
                if (it->children.isEmpty()) {
                    menu->addAction(icons::forItem(m_project.get(), it), title, this, [this, id = it->id] {
                        if (BinderItem *item = m_project ? m_project->item(id) : nullptr)
                            openQuickReference(item);
                    });
                } else {
                    QMenu *sub = menu->addMenu(icons::forItem(m_project.get(), it), title);
                    if (!it->isRootFolder()) {
                        sub->addAction(icons::forItem(m_project.get(), it), title, this, [this, id = it->id] {
                        if (BinderItem *item = m_project ? m_project->item(id) : nullptr)
                            openQuickReference(item);
                    });
                        sub->addSeparator();
                    }
                    fill(sub, it);
                }
            }
        };
        fill(openQr, m_project->root());
    });
    add(nav, {"reveal", ""});
    createMediaMenu(nav);
    QMenu *ed = nav->addMenu(tr("&Editor"));
    add(ed, {"lock", "", "closeCopyholder", "", "focusEditor", "switchEditor"});
    QMenu *affects = nav->addMenu(tr("Binder &Selection Affects"));
    for (QAction *ac : m_affectsGroup->actions())
        affects->addAction(ac);
    QMenu *inspect = nav->addMenu(tr("&Inspect"));
    add(inspect, {"goSynopsis", "goNotes", "", "inspect0", "inspect1", "inspect5", "inspect6", "inspect2", "inspect3", "inspect4"});
    // 0.94.0: the tabs of the writing tools (speech, translator) are in the list as well, under their tooltips;
    // 0.99.0: listed on opening (before the separator below), so that a tab added after the menu was made (Live Sync,
    // a tool of an add-on installed later) is there too; a hidden tab (Live Sync while it is off, Handwriting while
    // it is off) is not listed
    const int extraAt = int(inspect->actions().size());
    add(inspect, {"", "fixMindMap", "releaseMindMap"});
    QAction *extraEnd = inspect->actions().value(extraAt);
    connect(inspect, &QMenu::aboutToShow, this, [this, inspect, extraEnd] {
        if (m_inspector && extraEnd) {
            for (QAction *old : inspect->actions())
                if (old->property("qbExtraTab").isValid())
                    delete old;
            for (const QString &key : m_inspector->extraTabs()) {
                if (!m_inspector->extraTabVisible(key))
                    continue;
                auto *ac = new QAction(m_inspector->extraTabToolTip(key), inspect);
                ac->setProperty("qbExtraTab", key);
                connect(ac, &QAction::triggered, this, [this, key] {
                    a[QStringLiteral("showInspector")]->setChecked(true);
                    m_inspector->showExtraTab(key);
                });
                inspect->insertAction(extraEnd, ac);
            }
        }
    });
    connect(inspect, &QMenu::aboutToShow, this, [this] {
        const bool item = m_project && m_inspector->item();
        a[QStringLiteral("goSynopsis")]->setEnabled(item);
        a[QStringLiteral("goNotes")]->setEnabled(item);
    });
    add(nav, {"", "focusBinder"});

    // ---- Project
    QMenu *proj = mb->addMenu(tr("&Project"));
    proj->setProperty("qbNeedsProject", true);
    add(proj, {"newText", "newFolder"});
    m_templateMenu = proj->addMenu(icons::action(QStringLiteral("folder-templates")), tr("&New From Template"));
    connect(m_templateMenu, &QMenu::aboutToShow, this, [this] {
        m_templateMenu->clear();
        BinderItem *tf = m_project ? m_project->item(m_project->templatesFolderId) : nullptr;
        if (!tf || tf->children.isEmpty()) {
            m_templateMenu->addAction(tr("No templates folder set for this project"))->setEnabled(false);
            m_templateMenu->addAction(tr("Set Up in Project Settings…"), this, [this] {
                if (!m_project)
                    return;
                ProjectSettingsDialog dlg(m_project.get(), ProjectSettingsDialog::SpecialFolders, this);
                dlg.exec();
            });
            return;
        }
        for (BinderItem *t : tf->children) {
            const QString id = t->id;
            m_templateMenu->addAction(icons::forItem(m_project.get(), t), t->title, this,
                                      [this, id] { newItem(ItemType::Text, id); });
        }
    });
    add(proj, {"", "projectSettings", "settingsExport", "settingsImport", "", "targets", "keywords", "objectTemplates", "statistics"});
    for (QAction *ac : toolActionsAt(QStringLiteral("project")))
        proj->addAction(ac);
    add(proj, {"history", "", "emptyTrash", "deleteSnapshots"});
    connect(proj, &QMenu::aboutToShow, this, &MainWindow::updateSnapshotAction);

    // ---- Documents
    QMenu *docs = mb->addMenu(tr("&Documents"));
    docs->setProperty("qbNeedsProject", true);
    QMenu *snaps = docs->addMenu(icons::action(QStringLiteral("camera-photo")), tr("S&napshots"));
    add(snaps, {"snapshot", "snapshotTitle", "showSnapshots"});
    add(docs, {"", "rename", "duplicate", "group", "trash", ""});
    QMenu *splitMenu = docs->addMenu(tr("S&plit"));
    menuAlias(splitMenu, QStringLiteral("split"), tr("At &Selection"));
    menuAlias(splitMenu, QStringLiteral("splitTitle"), tr("With Selection as &Title"));
    menuAlias(docs, QStringLiteral("merge"), tr("&Merge"));
    QMenu *convert = docs->addMenu(tr("Con&vert"));
    add(convert, {"toFolder", "toText", "sheetToObject", "", "defaultFormatting"});
    docs->addSeparator();
    m_iconMenu = docs->addMenu(icons::action(QStringLiteral("preferences-desktop-icons")), tr("&Change Icon"));
    m_defaultTemplateMenu = docs->addMenu(tr("Default Template &for Subdocuments"));
    m_labelMenu = docs->addMenu(tr("&Label"));
    m_statusMenu = docs->addMenu(tr("&Status"));
    m_labelMenu->menuAction()->setProperty("qbWantsMnemonic", true); // (their titles are the project's own words, 0.99.0)
    m_statusMenu->menuAction()->setProperty("qbWantsMnemonic", true);
    // 0.64.2: the project's own names for labels and status, already when the Documents menu opens (before,
    // the submenus showed them only after they had been opened once)
    connect(docs, &QMenu::aboutToShow, this, [this] {
        m_labelMenu->setTitle(m_project && !m_project->labelTitle.isEmpty() ? m_project->labelTitle : tr("&Label"));
        m_statusMenu->setTitle(m_project && !m_project->statusTitle.isEmpty() ? m_project->statusTitle : tr("&Status"));
    });
    add(docs, {"includeCompile", "bookmark"});
    auto fillLabelStatus = [this] {
        m_labelMenu->clear();
        m_statusMenu->clear();
        if (!m_project)
            return;
        // (0.99.0: not when only the Alt letter makes the difference: the menu above has just given the titles one)
        for (auto [menu, title] : {std::pair<QMenu *, QString>{m_labelMenu, m_project->labelTitle},
                                   std::pair<QMenu *, QString>{m_statusMenu, m_project->statusTitle}}) {
            QString now = menu->title();
            now.remove(QLatin1Char('&'));
            if (now != title)
                menu->setTitle(title);
        }
        auto addLabel = [this](int id, const QString &name, const QColor &c) {
            QAction *ac = m_labelMenu->addAction(name);
            if (c.isValid()) {
                QPixmap pm(12, 12);
                pm.fill(c);
                ac->setIcon(QIcon(pm));
            }
            connect(ac, &QAction::triggered, this, [this, id] {
                for (BinderItem *it : actionItems()) {
                    it->label = id;
                    m_project->notifyItemChanged(it, false);
                }
            });
        };
        addLabel(-1, tr("No %1").arg(m_project->labelTitle), QColor());
        for (const Label &l : m_project->labels)
            addLabel(l.id, l.name, l.color);
        m_statusMenu->addAction(tr("No %1").arg(m_project->statusTitle), this, [this] {
            for (BinderItem *it : actionItems()) {
                it->status = -1;
                m_project->notifyItemChanged(it, false);
            }
        });
        for (const Status &s : m_project->statuses) {
            const int id = s.id;
            m_statusMenu->addAction(s.name, this, [this, id] {
                for (BinderItem *it : actionItems()) {
                    it->status = id;
                    m_project->notifyItemChanged(it, false);
                }
            });
        }
    };
    connect(m_labelMenu, &QMenu::aboutToShow, this, fillLabelStatus);
    connect(m_statusMenu, &QMenu::aboutToShow, this, fillLabelStatus);
    fillIconMenu(m_iconMenu);
    connect(m_iconMenu, &QMenu::aboutToShow, this, [this] { fillIconMenu(m_iconMenu); });
    connect(m_defaultTemplateMenu, &QMenu::aboutToShow, this, [this] {
        m_defaultTemplateMenu->clear();
        m_defaultTemplateMenu->addAction(tr("None"), this, [this] {
            for (BinderItem *it : actionItems()) {
                it->defaultTemplate.clear();
                m_project->markIndexDirty();
            }
        });
        BinderItem *tf = m_project ? m_project->item(m_project->templatesFolderId) : nullptr;
        if (!tf)
            return;
        for (BinderItem *t : tf->children) {
            const QString id = t->id;
            m_defaultTemplateMenu->addAction(t->title, this, [this, id] {
                for (BinderItem *it : actionItems()) {
                    it->defaultTemplate = id;
                    m_project->markIndexDirty();
                }
            });
        }
    });

    // ---- Format
    QMenu *format = mb->addMenu(tr("F&ormat"));
    format->setProperty("qbNeedsProject", true);
    QMenu *fontMenu = format->addMenu(icons::action(QStringLiteral("font")), tr("&Font"));
    add(fontMenu, {"showFonts", "", "bold", "italic", "underline", "strike", "superscript", "subscript", "", "fontBigger",
                   "fontSmaller", "", "textColor", "textColorAuto"});
    createFontMenu(fontMenu); // 0.94.0: the commands for fonts that are not on the computer yet (before: Navigate > Fonts)
    QMenu *paraMenu = format->addMenu(tr("&Paragraph"));
    add(paraMenu, {"paragraph", "", "alignLeft", "alignCenter", "alignRight", "alignJustify", ""});
    QMenu *lineMenu = paraMenu->addMenu(tr("Line &Spacing"));
    add(lineMenu, {"line100", "line109", "line115", "line120", "line150", "line200", ""});
    lineMenu->addAction(tr("Other…"), this, [this] { a[QStringLiteral("paragraph")]->trigger(); });
    add(paraMenu, {"indentMore", "indentLess", "", "resetParagraph"});
    m_styleMenu = format->addMenu(tr("&Style"));
    m_styleMenu->setObjectName(QStringLiteral("styleMenu"));
    fillStyleMenu(m_styleMenu, nullptr, true);
    connect(m_styleMenu, &QMenu::aboutToShow, this, [this] { fillStyleMenu(m_styleMenu, nullptr, true); });
    QMenu *lists = format->addMenu(tr("&Lists"));
    add(lists, {"bullets", "numbers", "indent", "outdent"});
    // tables and pictures (0.62)
    QMenu *tableMenu = format->addMenu(icons::action(QStringLiteral("insert-table")), tr("&Table"));
    tableMenu->setObjectName(QStringLiteral("tableMenu"));
    add(tableMenu, {"tableRowAbove", "tableRowBelow", "tableColLeft", "tableColRight", "", "tableDeleteRows", "tableDeleteCols",
                    "tableDelete", "", "tableMerge", "tableSplit", "", "tableCellColor", "tableCellColorClear", "", "tableProperties"});
    add(format, {"picture"});
    add(format, {"", "highlight", "", "copyFormat", "pasteFormat", "clearFormat", ""});
    QMenu *rev = format->addMenu(tr("&Revision Mode"));
    for (int i = 0; i <= 5; ++i)
        rev->addAction(a[QStringLiteral("rev%1").arg(i)]);
    createScriptMenu(format);
    add(format, {"", "citations", "", "defaultTextFormatting"});

    // ---- Window
    QMenu *window = mb->addMenu(tr("&Window"));
    window->setObjectName(QStringLiteral("windowMenu"));
    const QList<QAction *> windowTools = toolActionsAt(QStringLiteral("window"));
    if (!windowTools.isEmpty()) {
        window->addSeparator();
        for (QAction *ac : windowTools)
            window->addAction(ac);
    }
    add(window, {"", "objectsWindow", "", "floatQuickRef", "closeQuickRefs"});
    // open Quick Reference windows at the end of the menu
    connect(window, &QMenu::aboutToShow, this, [this, window] {
        for (QAction *old : window->findChildren<QAction *>(QStringLiteral("qbWindowEntry"), Qt::FindDirectChildrenOnly))
            delete old;
        bool first = true;
        for (QWidget *w : QApplication::topLevelWidgets()) {
            auto *qr = qobject_cast<QuickRefWindow *>(w);
            if (!qr || !qr->isVisible())
                continue;
            if (first) {
                auto *sep = new QAction(window);
                sep->setSeparator(true);
                sep->setObjectName(QStringLiteral("qbWindowEntry"));
                window->addAction(sep);
                first = false;
            }
            auto *entry = new QAction(icons::action(QStringLiteral("window")), qr->windowTitle().replace(QLatin1Char('&'), QLatin1String("&&")), window);
            entry->setObjectName(QStringLiteral("qbWindowEntry"));
            connect(entry, &QAction::triggered, qr, [qr] {
                qr->showNormal();
                qr->raise();
                qr->activateWindow();
            });
            window->addAction(entry);
        }
    });

    // ---- Help
    QMenu *help = mb->addMenu(tr("&Help"));
    // 0.94.0: one place per topic: the add-ons and the check for updates, the program's own files and the developer's
    // help in submenus; Find Command searches all menus
    add(help, {"findCommand", "", "manual", "quickStart", "welcome", "placeholders", "keyboardShortcuts", "", "mindMapHelp", ""});
    QMenu *addons = help->addMenu(icons::action(QStringLiteral("preferences-plugin")), tr("Add-&ons and Updates"));
    addons->setObjectName(QStringLiteral("addonsMenu"));
    add(addons, {"addonManager", "installPackage", "", "updateCheckNow", "updateCheckAuto"});
    add(help, {"integrate"});
    connect(help, &QMenu::aboutToShow, this, &MainWindow::updateApplicationMenuAction);
    updateApplicationMenuAction();
    QMenu *trouble = help->addMenu(icons::action(QStringLiteral("dialog-information")), tr("&Troubleshooting and Development"));
    trouble->setObjectName(QStringLiteral("troubleMenu"));
    add(trouble, {"systemInfo", "thisComputer", "crashReports", "", "pluginFolder", "developerGuide"});
    add(help, {"", "reportProblem", "", "licenses", "about"});
    add(help, {"", "uninstall"});   // 0.104.0 (item 235)

    // binder footer menus
    m_addMenu = new QMenu(this);
    add(m_addMenu, {"newText", "newFolder"});
    m_addMenu->addMenu(m_templateMenu);
    add(m_addMenu, {"", "importFiles"});
    m_binderGearMenu = new QMenu(this);
    connect(m_binderGearMenu, &QMenu::aboutToShow, this, [this] {
        m_binderGearMenu->clear();
        fillItemMenu(m_binderGearMenu);
    });
    m_binder->setFooterMenus(m_addMenu, m_binderGearMenu);
    for (QAction *top : mb->actions())
        watchMnemonics(top->menu());
}

// ------------------------------------------------------------------ toolbars

namespace {

QToolButton *barButton(const QString &name)
{
    auto *b = new QToolButton;
    b->setObjectName(name);
    b->setAutoRaise(true);
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

} // namespace

void MainWindow::createToolBars()
{
    // 0.91.0: seven toolbars in two rows (toolbars::Bar). Each has a grip at its front: dragged, the bar takes another
    // place in its row, another row, or the bottom edge of the window. 0.91.1: the places and the drag are BarDock's
    // (ui/BarDock.*; settings window/barRows), made in the constructor once the icon bar exists.
    for (toolbars::Bar b : toolbars::allBars()) {
        auto *bar = new GripBar(toolbars::barName(b), this);
        bar->setObjectName(toolbars::barObjectName(b));
        bar->setMovable(true);
        bar->setFloatable(false);
        bar->setAllowedAreas(Qt::AllToolBarAreas); // (0.105.0, item 249: the left and right edges too)
        m_bars[int(b)] = bar; // (0.99.0: every bar has the one size of applyToolbarSize(), the format bars too)
    }
    m_toolbar = m_bars[int(toolbars::Bar::Main)];
    m_formatBar = m_bars[int(toolbars::Bar::Format)];
    placeToolBars();
    connect(a[QStringLiteral("showToolbar")], &QAction::toggled, this, [this] { applyBarVisibility(); });

    // The controls are made once and live in widget actions of the window, so
    // a bar can be rebuilt (or do without one of them) and they keep their state.
    auto wrap = [this](const QString &id, QWidget *w) {
        auto *wa = new QWidgetAction(this);
        wa->setDefaultWidget(w);
        m_barItems.insert(id, wa);
        if (auto *b = qobject_cast<QToolButton *>(w))
            m_barButtons << b;
    };

    // View: the parts of the window and the layouts
    auto *viewBtn = barButton(QStringLiteral("viewButton"));
    viewBtn->setIcon(icons::action(QStringLiteral("view-sidetree")));
    viewBtn->setText(tr("View"));
    viewBtn->setToolTip(tr("Show or hide the binder, the collections and the inspector; layouts"));
    viewBtn->setPopupMode(QToolButton::InstantPopup);
    auto *viewMenu = new QMenu(viewBtn);
    for (const char *k : {"showBinder", "showCollections", "showInspector"})
        viewMenu->addAction(a[QLatin1String(k)]);
    viewMenu->addSeparator();
    viewMenu->addMenu(m_layoutMenu);
    viewMenu->addSeparator();
    viewMenu->addAction(a[QStringLiteral("pageView")]);
    viewMenu->addSeparator();
    for (const char *k : {"showFormatBar", "showRuler", "showInvisibles", "customizeToolbars"})
        viewMenu->addAction(a[QLatin1String(k)]);
    viewBtn->setMenu(viewMenu);
    wrap(QStringLiteral("view"), viewBtn);

    auto *addBtn = barButton(QStringLiteral("addButton"));
    addBtn->setDefaultAction(a[QStringLiteral("newText")]);
    addBtn->setMenu(m_addMenu);
    addBtn->setPopupMode(QToolButton::MenuButtonPopup);
    wrap(QStringLiteral("add"), addBtn);

    auto *searchBtn = barButton(QStringLiteral("searchButton"));
    searchBtn->setDefaultAction(a[QStringLiteral("projectSearch")]);
    auto *searchMenu = new QMenu(searchBtn);
    searchMenu->addAction(a[QStringLiteral("projectSearch")]);
    searchMenu->addAction(a[QStringLiteral("find")]); // 0.99.0: the Find command itself, not "Search in Document…"
    searchMenu->addSeparator();
    for (const char *k : {"projectReplace", "replace", "findFormat"})
        searchMenu->addAction(a[QLatin1String(k)]);
    searchMenu->addSeparator();
    for (const char *k : {"findNext", "findPrev"})
        searchMenu->addAction(a[QLatin1String(k)]);
    searchBtn->setMenu(searchMenu);
    searchBtn->setPopupMode(QToolButton::MenuButtonPopup);
    wrap(QStringLiteral("searchMenu"), searchBtn);

    m_quickSearch = new TargetLineEdit;
    m_quickSearch->setObjectName(QStringLiteral("quickSearch"));
    m_quickSearch->setPlaceholderText(tr("Quick search (titles, synopses, text)"));
    m_quickSearch->setClearButtonEnabled(true);
    m_quickSearch->setMinimumWidth(240); // (0.91.0: 260 before; the Search bar is as wide as its controls)
    m_quickSearch->setMaximumWidth(380);
    // 0.109.1 (item 363): Previous and Next match inside the field, as on Linux (Next added first: Qt shows X, Previous, Next)
    auto searchAction = [this](const QString &name, const QString &label, const QString &tip, const QString &icon) {
        auto *action = new QAction(icons::action(icon), label, this);
        action->setObjectName(name);
        action->setToolTip(tip);
        action->setVisible(false);
        quicksearch::addTrailingAction(m_quickSearch, action);
        return action;
    };
    m_quickNext = searchAction(QStringLiteral("quickSearchNext"), tr("Next match"),
                               tr("Next match: the next one in this document, then the first one of the next document in the list"),
                               QStringLiteral("go-down"));
    m_quickPrevious = searchAction(QStringLiteral("quickSearchPrev"), tr("Previous match"),
                                   tr("Previous match: the one before in this document, then the last one of the document above in the list"),
                                   QStringLiteral("go-up"));
    wrap(QStringLiteral("search"), m_quickSearch);
    // 0.106.0 (item 254): on an upright toolbar an icon that opens the quick search in a small popup; the field there types into
    // this one (its list of matches under the popup's field)
    turned::markField(m_quickSearch, icons::action(QStringLiteral("edit-find")), [this](QWidget *popup) -> QWidget * {
        auto *ed = new QLineEdit(popup);
        ed->setObjectName(QStringLiteral("quickSearchPopupField"));
        ed->setPlaceholderText(m_quickSearch->placeholderText());
        ed->setClearButtonEnabled(true);
        quicksearch::addTrailingAction(ed, m_quickNext);
        quicksearch::addTrailingAction(ed, m_quickPrevious);
        ed->setMinimumWidth(280);
        ed->setText(m_quickSearch->text());
        if (m_completer) {
            m_completer->setWidget(ed);
            connect(m_completer, qOverload<const QModelIndex &>(&QCompleter::activated), popup, &QWidget::close, Qt::QueuedConnection);
        }
        connect(ed, &QLineEdit::textEdited, this, [this](const QString &t) {
            m_quickSearch->setText(t);
        });
        connect(ed, &QLineEdit::returnPressed, this, [this] { Q_EMIT m_quickSearch->returnPressed(); });
        connect(ed, &QObject::destroyed, this, [this] {
            if (m_completer && m_quickSearch)
                m_completer->setWidget(m_quickSearch);
        });
        return ed;
    });

    auto *bmBtn = barButton(QStringLiteral("bookmarksButton"));
    bmBtn->setIcon(icons::action(QStringLiteral("bookmarks")));
    bmBtn->setText(tr("Bookmarks"));
    bmBtn->setToolTip(tr("Project bookmarks"));
    bmBtn->setPopupMode(QToolButton::InstantPopup);
    m_bookmarkMenu = new QMenu(bmBtn);
    bmBtn->setMenu(m_bookmarkMenu);
    connect(m_bookmarkMenu, &QMenu::aboutToShow, this, [this] {
        m_bookmarkMenu->clear();
        if (!m_project)
            return;
        for (const Bookmark &b : m_project->projectBookmarks) {
            if (b.isInternal()) {
                BinderItem *it = m_project->item(b.internalId());
                if (!it)
                    continue;
                m_bookmarkMenu->addAction(icons::forItem(m_project.get(), it), it->title, this, [this, id = it->id] {
                    // looked up again when chosen (0.64.2): the project may have changed since
                    if (BinderItem *item = m_project && m_active ? m_project->item(id) : nullptr)
                        loadInPane(m_active, {item});
                });
            } else {
                const QString target = b.target;
                m_bookmarkMenu->addAction(b.title, this, [this, target] { links::open(this, target); });
            }
        }
        if (m_project->projectBookmarks.isEmpty())
            m_bookmarkMenu->addAction(tr("No project bookmarks yet"))->setEnabled(false);
        m_bookmarkMenu->addSeparator();
        m_bookmarkMenu->addAction(a[QStringLiteral("bookmark")]);
    });
    wrap(QStringLiteral("bookmarks"), bmBtn);

    auto *noteBtn = barButton(QStringLiteral("notesButton"));
    noteBtn->setDefaultAction(a[QStringLiteral("comment")]);
    auto *noteMenu = new QMenu(noteBtn);
    for (const char *k : {"comment", "footnote", "annotation", "inlineFootnote"})
        noteMenu->addAction(a[QLatin1String(k)]);
    noteBtn->setMenu(noteMenu);
    noteBtn->setPopupMode(QToolButton::MenuButtonPopup);
    wrap(QStringLiteral("notes"), noteBtn);

    auto *layoutBtn = barButton(QStringLiteral("layoutsButton"));
    layoutBtn->setIcon(icons::action(QStringLiteral("view-split-left-right")));
    layoutBtn->setText(tr("Layouts"));
    layoutBtn->setToolTip(tr("Window layouts"));
    layoutBtn->setPopupMode(QToolButton::InstantPopup);
    layoutBtn->setMenu(m_layoutMenu);
    wrap(QStringLiteral("layoutsButton"), layoutBtn);

    // the theme list with its filter (0.90.2)
    wrap(QStringLiteral("themePicker"), new ThemePicker);
    // 0.99.0 (item 112): the handwriting button (four looks); on the Tools bar, shown only when it is switched on
    wrap(QStringLiteral("handwriting"), m_handwriting->button());
    m_handwriting->setBarAction(m_barItems.value(QStringLiteral("handwriting")));
    // a Tools bar the writer arranged before has no such button: switching it on puts it at the end of that bar
    connect(m_handwriting->showButtonAction(), &QAction::toggled, this, [this](bool on) {
        if (!on)
            return;
        for (toolbars::Bar b : toolbars::allBars())
            if (toolbars::configured(b).contains(QStringLiteral("handwriting")))
                return;
        AppSettings &st = AppSettings::instance();
        if (st.toolbarTools.isEmpty())
            st.toolbarTools = toolbars::standard(toolbars::Bar::Tools);
        else
            st.toolbarTools << QStringLiteral("handwriting");
        st.notifyChanged();
        rebuildToolBars();
    });
    // on a crowded toolbar (large icons, text beside them, a narrow window) it gives way to the quick search (only
    // where the writer put both on one bar: since 0.91.0 they stand on bars of their own)
    for (toolbars::Bar b : toolbars::allBars())
        if (!toolbars::isFormatBar(b))
            ThemePicker::giveWay(m_bars[int(b)], m_barItems.value(QStringLiteral("themePicker")), m_quickSearch);

    // right-click on a bar: what is shown, the standard places, and the editor for the buttons
    for (toolbars::Bar b : toolbars::allBars()) {
        QToolBar *bar = m_bars[int(b)];
        bar->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(bar, &QWidget::customContextMenuRequested, this, [this, bar, b](const QPoint &pos) {
            QMenu menu;
            menu.setObjectName(QStringLiteral("barsMenu"));
            fillBarsMenu(&menu, int(b));
            menu.exec(bar->mapToGlobal(pos));
        });
    }

    // quick search completer
    m_completerModel = new QStandardItemModel(this);
    auto *results = new SearchCompleter(m_completerModel, this);
    m_completer = results;
    m_completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
    m_completer->setMaxVisibleItems(22);
    m_quickSearch->setCompleter(m_completer);
    quicksearch::skipHeadings(m_completer); // 0.106.2 (item 259): Down and Up go from hit to hit, past the headings
    auto *qsTimer = new QTimer(this);
    m_quickTimer = qsTimer;
    results->reopen = [qsTimer] { qsTimer->start(); };
    qsTimer->setSingleShot(true);
    qsTimer->setInterval(200);
    // 0.109.1 (item 363), the combined quick search: while the writer types, the old list and the marks stay until the new list is
    // ready (0.2 s after the last key, from 2 letters on); fewer than 2 letters fold the list up and hide the arrows; an emptied
    // field (its X, or every letter deleted) takes the list, the marks and the arrows away
    connect(m_quickSearch, &QLineEdit::textChanged, this, [this, qsTimer](const QString &text) {
        const QString term = text.trimmed();
        if (term.size() >= 2) {
            qsTimer->start();
            return;
        }
        qsTimer->stop();
        m_completer->popup()->hide();
        m_completerModel->clear();
        m_quickRows.clear();
        m_quickPosition = -1;
        m_quickPrevious->setVisible(false);
        m_quickNext->setVisible(false);
        if (term.isEmpty()) {
            m_quickDocument.clear();
            if (m_quickSearchMark) {
                m_quickSearchMark = false;
                applySearchHighlights();
            }
        }
    });
    connect(qsTimer, &QTimer::timeout, this, [this] { fillQuickSearch(); });
    // an entry opened (a click, Enter, or an arrow): the document opens, is selected in the binder, every match is marked and the
    // first one (the last one, when Previous came from the next document) is selected; the list folds up, the field keeps the text
    auto openFinding = [this, qsTimer](const QModelIndex &idx, bool atLast) {
        if (!m_project || !m_active)
            return;
        const QString id = idx.data(Qt::UserRole + 1).toString();
        const int kind = idx.data(Qt::UserRole + 4).toInt();
        const QString term = m_quickSearch->text().trimmed();
        BinderItem *it = m_project->item(id);
        if (!it || term.size() < 2)
            return;
        qsTimer->stop();
        m_quickDocument = id;
        m_quickPosition = int(m_quickRows.indexOf(idx.row()));
        m_completer->popup()->hide();
        EditorPane *pane = m_active;
        loadInPane(pane, {it});
        m_updatingUi = true;
        m_binder->select({it}, false);
        m_updatingUi = false;
        m_quickSearchMark = true;
        QTimer::singleShot(0, pane, [this, pane, term, id, kind, atLast] {
            if (!m_project || !m_quickSearchMark || pane != m_active || term != m_quickSearch->text().trimmed()
                || pane->items().size() != 1 || pane->items().first()->id != id)
                return;
            pane->focusEditor();
            pane->setSearchHighlight(term);
            const bool found = atLast ? pane->revealLastMatch() : pane->revealFirstMatch();
            if (!found && kind == int(QuickHit::Title))
                showMessage(tr("Found in the title."), 4000);
            else if (!found && kind == int(QuickHit::Synopsis))
                showMessage(tr("Found in the synopsis."), 4000);
        });
    };
    connect(m_completer, qOverload<const QModelIndex &>(&QCompleter::activated), this,
            [openFinding](const QModelIndex &idx) { openFinding(idx, false); });
    // Previous and Next: the next match inside the open document; after its last match the next document of the list at its first
    // match; after the last document the first one again (Previous the same way backward). A document found only by its title or
    // synopsis is opened by one press and left by the next.
    auto step = [this, openFinding](int direction) {
        if (m_quickTimer->isActive()) {
            m_quickTimer->stop();
            fillQuickSearch(false);
        }
        const int count = int(m_quickRows.size());
        if (!count)
            return;
        EditorPane *pane = m_active;
        if (m_quickPosition >= 0 && m_quickSearchMark && pane && pane->items().size() == 1
            && pane->items().first()->id == m_quickDocument && pane->stepMatch(direction < 0))
            return;
        int next = m_quickPosition < 0 ? (direction > 0 ? 0 : count - 1) : m_quickPosition + direction;
        bool wrapped = false;
        if (next >= count) {
            next = 0;
            wrapped = m_quickPosition >= 0;
        } else if (next < 0) {
            next = count - 1;
            wrapped = m_quickPosition >= 0;
        }
        openFinding(m_completerModel->index(m_quickRows.at(next), 0), direction < 0);
        if (wrapped)
            QTimer::singleShot(0, this, [this, direction] {
                showMessage(direction > 0 ? tr("Continued from the first match.") : tr("Continued from the last match."), 4000);
            });
    };
    connect(m_quickPrevious, &QAction::triggered, this, [step] { step(-1); });
    connect(m_quickNext, &QAction::triggered, this, [step] { step(1); });

    createColorButtons();

    // ---- format bar
    // (0.91.0: the format toolbars are made with the others at the top of this function)
    connect(a[QStringLiteral("showFormatBar")], &QAction::toggled, this, [this] { applyBarVisibility(); });

    auto *styleCombo = new StyleCombo;
    // the popup is the chosen style list with the style commands below it (0.40.3)
    styleCombo->fillPopup = [this](QMenu *menu) { fillStyleList(menu, nullptr); };
    m_styleCombo = styleCombo;
    m_styleCombo->setObjectName(QStringLiteral("styleCombo"));
    m_styleCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    rebuildStyleCombo();
    m_styleCombo->setToolTip(tr("Style of the paragraph or of the selected text"));
    m_styleCombo->setFocusPolicy(Qt::NoFocus);
    wrap(QStringLiteral("styleCombo"), m_styleCombo);
    turned::markList(m_styleCombo, [this](QMenu *menu) { fillStyleList(menu, nullptr); }); // (0.106.0, item 254: the same list)
    connect(m_styleCombo, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        if (TextEditor *e = editor()) {
            e->applyStyle(m_styleCombo->itemData(i).toString());
            e->setFocus();
            updateFormatBar();
        }
    });
    m_fontCombo = new QFontComboBox;
    m_fontCombo->setMaximumWidth(200);
    m_fontCombo->setFocusPolicy(Qt::NoFocus);
    m_fontCombo->setToolTip(tr("Font of the selected text"));
    wrap(QStringLiteral("fontCombo"), m_fontCombo);
    turned::markList(m_fontCombo); // (0.106.0, item 254)
    connect(m_fontCombo, &QFontComboBox::currentFontChanged, this, [this](const QFont &f) {
        if (m_updatingUi)
            return;
        if (TextEditor *e = editor()) {
            direct::CharSpec sp;
            sp.family = f.family();
            applyFontFromBar(sp, direct::Family);
            e->setFocus();
        }
    });
    m_sizeSpin = new QDoubleSpinBox;
    m_sizeSpin->setRange(6, 96);
    m_sizeSpin->setDecimals(1);
    m_sizeSpin->setFocusPolicy(Qt::ClickFocus);
    m_sizeSpin->setToolTip(tr("Font size of the selected text in points"));
    // the arrows change the text at once, typed values with Enter
    m_sizeSpin->setKeyboardTracking(false);
    wrap(QStringLiteral("sizeSpin"), m_sizeSpin);
    // 0.106.0 (item 254): on an upright toolbar an icon that opens the size in a small popup
    turned::markField(m_sizeSpin, icons::action(QStringLiteral("format-font-size-more")), [this](QWidget *popup) -> QWidget * {
        auto *spin = new QDoubleSpinBox(popup);
        spin->setObjectName(QStringLiteral("sizeSpinPopupField"));
        spin->setRange(m_sizeSpin->minimum(), m_sizeSpin->maximum());
        spin->setDecimals(m_sizeSpin->decimals());
        spin->setValue(m_sizeSpin->value());
        spin->setKeyboardTracking(false);
        spin->setToolTip(m_sizeSpin->toolTip());
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this](double v) { m_sizeSpin->setValue(v); });
        connect(spin, &QDoubleSpinBox::editingFinished, popup, &QWidget::close);
        return spin;
    });
    connect(m_sizeSpin, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (m_updatingUi || !editor())
            return;
        if (qAbs(editor()->fontSizeAtCursor() - v) < 0.05 && !editor()->textCursor().hasSelection())
            return;
        direct::CharSpec sp;
        sp.size = v;
        applyFontFromBar(sp, direct::Size);
    });
    connect(m_sizeSpin, &QDoubleSpinBox::editingFinished, this, [this] {
        if (TextEditor *e = editor(); e && m_sizeSpin->hasFocus())
            e->setFocus(); // Enter goes back to the text
    });
    m_lineCombo = new QComboBox;
    m_lineCombo->setToolTip(tr("Line spacing of the paragraph"));
    m_lineCombo->setFocusPolicy(Qt::NoFocus);
    // 1.09: the writer's standard since 0.21.2 (shown as "Other…" before)
    for (double sp : {1.0, 1.09, 1.15, 1.2, 1.5, 2.0})
        m_lineCombo->addItem(QLocale().toString(sp, 'f', qRound(sp * 100) % 10 ? 2 : 1) + QStringLiteral("x"), sp);
    m_lineCombo->addItem(tr("Other…"), 0.0);
    wrap(QStringLiteral("lineCombo"), m_lineCombo);
    turned::markList(m_lineCombo); // (0.106.0, item 254)
    connect(m_lineCombo, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        TextEditor *e = editor();
        if (!e)
            return;
        const double sp = m_lineCombo->itemData(i).toDouble();
        if (sp > 0)
            e->setLineSpacing(sp);
        else
            showParagraphDialog(e);
        e->setFocus();
        updateFormatBar();
    });

    // the paragraph buttons (0.60.4): a menu of usual values and "Other..." each
    const char *paraIds[4] = {"spaceBefore", "spaceAfter", "indentFirst", "indentLeft"};
    const char *paraIcons[4] = {icons::kSpaceBefore, icons::kSpaceAfter, icons::kIndentFirst, icons::kIndentLeft};
    const QString paraTips[4] = {tr("Space before the paragraph (pt)"), tr("Space after the paragraph (pt)"),
                                 tr("Indent of the first line"), tr("Indent of the whole paragraph")};
    for (int i = 0; i < 4; ++i) {
        auto *b = new QToolButton;
        b->setObjectName(QLatin1String("para_") + QLatin1String(paraIds[i]));
        b->setIcon(icons::action(QLatin1String(paraIcons[i])));
        b->setToolTip(paraTips[i]);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        b->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(b);
        menu->setObjectName(QLatin1String("paraMenu_") + QLatin1String(paraIds[i]));
        connect(menu, &QMenu::aboutToShow, this, [this, menu, i] { fillParagraphMenu(menu, i); });
        b->setMenu(menu);
        m_paraButtons[i] = b;
        wrap(QLatin1String(paraIds[i]), b);
    }
}

// The menu of a paragraph button: the value at the cursor is ticked; spacing in pt, indents in
// the unit of the ruler (cm or in).
void MainWindow::fillParagraphMenu(QMenu *menu, int which)
{
    menu->clear();
    TextEditor *e = editor();
    if (!e)
        return;
    const direct::ParaSpec now = e->paraSpecAtCursor();
    const bool spacing = which < 2;
    const double currentPx = which == 0 ? now.before : which == 1 ? now.after : which == 2 ? now.first : now.left;
    const double current = spacing ? direct::pxToPt(currentPx) : units::fromPx(currentPx);
    const bool cm = units::metric();
    const QList<double> values = spacing ? QList<double>{0, 3, 6, 9, 12, 18}
                                 : which == 2 ? (cm ? QList<double>{0, 0.5, 0.75, 1, 1.25, 1.5} : QList<double>{0, 0.25, 0.375, 0.5, 0.75, 1})
                                              : (cm ? QList<double>{0, 0.5, 1, 1.5, 2, 3} : QList<double>{0, 0.25, 0.5, 0.75, 1, 1.5});
    const QString unit = spacing ? tr(" pt") : units::suffix();
    const int decimals = spacing ? 1 : (cm ? 2 : 3);
    auto show = [&](double v) {
        QString t = QLocale().toString(v, 'f', decimals);
        // 6.0 -> 6, 0.50 -> 0.5
        if (t.contains(QLocale().decimalPoint())) {
            while (t.endsWith(QLatin1Char('0')))
                t.chop(1);
            if (t.endsWith(QLocale().decimalPoint()))
                t.chop(1);
        }
        return t + unit;
    };
    auto apply = [this, which, spacing](double v) {
        TextEditor *ed = editor();
        if (!ed)
            return;
        direct::ParaSpec s;
        const double px = spacing ? direct::ptToPx(v) : units::toPx(v);
        switch (which) {
        case 0: s.bits = direct::Before; s.before = px; break;
        case 1: s.bits = direct::After; s.after = px; break;
        case 2: s.bits = direct::First; s.first = px; break;
        default: s.bits = direct::Left; s.left = px; break;
        }
        ed->applyParaSpec(s);
        ed->setFocus();
        updateFormatBar();
    };
    auto *group = new QActionGroup(menu);
    bool known = false;
    for (double v : values) {
        QAction *ac = menu->addAction(show(v));
        ac->setCheckable(true);
        const bool on = qAbs(v - current) < (spacing ? 0.05 : 0.005);
        ac->setChecked(on);
        known = known || on;
        ac->setData(v);
        group->addAction(ac);
        connect(ac, &QAction::triggered, this, [apply, v] { apply(v); });
    }
    menu->addSeparator();
    QAction *other = menu->addAction(known ? tr("Other...") : tr("Other (%1)...").arg(show(current)));
    other->setObjectName(QStringLiteral("paraOther"));
    other->setCheckable(!known);
    other->setChecked(!known);
    const QString title = m_paraButtons[which]->toolTip();
    connect(other, &QAction::triggered, this, [this, apply, current, spacing, which, title, unit] {
        bool ok = false;
        const double lo = spacing ? 0 : which == 2 ? units::fromPx(-1000) : 0;
        const double hi = spacing ? 400 : units::fromPx(2000);
        const double v = QInputDialog::getDouble(this, title, tr("%1 in%2:").arg(title.section(QLatin1String(" ("), 0, 0), unit), current, lo,
                                                 hi, spacing ? 1 : 2, &ok, Qt::WindowFlags(), spacing ? 0.5 : (units::metric() ? 0.25 : 0.125));
        if (ok)
            apply(v);
    });
}

void MainWindow::createFormatBar() {} // part of createToolBars() since 0.6

QAction *MainWindow::barItem(const QString &id) const
{
    if (QAction *w = m_barItems.value(id))
        return w;
    // commands only; the lists that come and go (styles, layouts) would leave holes; the
    // commands of writing tools stay while the tool is installed (0.61)
    if (!toolbars::usableOnBar(id))
        return nullptr;
    return a.value(id);
}

void MainWindow::rebuildToolBars()
{
    if (!m_toolbar || !m_formatBar)
        return;
    const AppSettings &s = AppSettings::instance();
    const QList<toolbars::Bar> all = toolbars::allBars();
    QStringList lists[toolbars::BarCount];
    QString signature;
    for (toolbars::Bar b : all) {
        lists[int(b)] = toolbars::configured(b);
        signature += lists[int(b)].join(QLatin1Char(',')) + QLatin1Char('#');
    }
    signature += QString::number(s.toolbarIconSize) + s.toolbarStyle;
    // 0.108.0 (item 329): putting Handwriting on a bar (the editor for the buttons) switches its button on, taking it off
    // every bar switches it off. Only a change of the bars counts: the standard Tools bar holds it while the button is off.
    {
        bool onBar = false;
        for (toolbars::Bar b : all)
            onBar = onBar || lists[int(b)].contains(QStringLiteral("handwriting"));
        if (m_handwriting && m_handwritingBarKnown && onBar != m_handwritingOnBar) {
            QAction *show = m_handwriting->showButtonAction();
            if (show->isChecked() != onBar)
                show->setChecked(onBar);
        }
        m_handwritingOnBar = onBar;
        m_handwritingBarKnown = m_handwriting != nullptr;
    }
    applyBarVisibility(); // (the editor for the buttons switches a bar off when it is left empty)
    applyToolbarSize();   // (also for a changed size alone, and for the bars made after the first call)
    if (signature == m_builtBars)
        return;
    m_builtBars = signature;

    for (QToolBar *bar : m_bars)
        bar->clear();
    // the theme list shows again; if the new bar is too crowded it gives way to the search once more (ThemePicker)
    if (QAction *tp = m_barItems.value(QStringLiteral("themePicker")))
        tp->setVisible(true);
    qDeleteAll(m_barOwned);
    m_barOwned.clear();
    QSet<QString> placed; // a control exists once
    for (toolbars::Bar b : all) {
        QToolBar *bar = m_bars[int(b)];
        for (const QString &id : lists[int(b)]) {
            if (id == toolbars::Separator) {
                auto *sep = new QAction(this);
                sep->setSeparator(true);
                m_barOwned << sep;
                bar->addAction(sep);
            } else if (id == toolbars::Spacer) {
                auto *space = new QWidget;
                space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
                auto *wa = new QWidgetAction(this);
                wa->setDefaultWidget(space);
                m_barOwned << wa;
                bar->addAction(wa);
            } else if (id == QLatin1String("viewModes")) {
                if (placed.contains(id))
                    continue;
                for (const char *k : {"viewText", "viewCork", "viewOutline"})
                    bar->addAction(a[QLatin1String(k)]);
                placed.insert(id);
            } else if (QAction *ac = barItem(id)) {
                if (m_barItems.contains(id)) {
                    if (placed.contains(id))
                        continue;
                    placed.insert(id);
                }
                bar->addAction(ac);
            }
        }
    }

    const Qt::ToolButtonStyle style = s.toolbarStyle == QLatin1String("beside") ? Qt::ToolButtonTextBesideIcon
                                      : s.toolbarStyle == QLatin1String("under") ? Qt::ToolButtonTextUnderIcon
                                                                                 : Qt::ToolButtonIconOnly;
    // the text beside or under the icons is that of the main toolbars (the first row's); the size is every bar's
    for (toolbars::Bar b : all)
        if (!toolbars::isFormatBar(b))
            m_bars[int(b)]->setToolButtonStyle(style);
    for (QToolButton *b : m_barButtons)
        b->setToolButtonStyle(style);
    m_appliedBarSize = 0; // (the buttons were made again: their icon size is set anew)
    applyToolbarSize();
    installToolbarDropTargets();
    placeToolButtons();
}

// 0.99.0: one size for all bars (View > Toolbars > Toolbar Size, the bars' right-click menu, Customize Toolbars): the icons
// of every bar and of the buttons among the controls, and the font of the boxes (style list, font, size, line spacing, quick
// search, theme list, profile button). The system's display scaling stays on top of it (the pixel sizes are device independent).
void MainWindow::applyToolbarSize()
{
    const int side = qBound(16, AppSettings::instance().toolbarIconSize, 48);
    // the commands of the size menu show the one in use (their handlers ignore this call: setToolbarSize checks the size)
    if (m_toolbarSizeGroup)
        for (QAction *ac : m_toolbarSizeGroup->actions())
            if (ac->data().toInt() == toolbars::nearestSize(side) && !ac->isChecked())
                ac->setChecked(true);
    if (side == m_appliedBarSize)
        return;
    m_appliedBarSize = side;
    const QSize size(side, side);
    QList<QToolBar *> bars;
    for (toolbars::Bar b : toolbars::allBars())
        bars << m_bars[int(b)];
    bars << m_iconBar << m_profileBar << m_labelBar << m_statusesBar << m_readAloudBar;
    for (QToolBar *bar : std::as_const(bars))
        if (bar)
            bar->setIconSize(size);
    for (QToolButton *b : std::as_const(m_barButtons))
        b->setIconSize(size);
    // the buttons inside the widgets of the bars (the theme picker's, the profile button) follow, too
    for (QToolBar *bar : std::as_const(bars))
        if (bar)
            for (QToolButton *b : bar->findChildren<QToolButton *>())
                if (b->objectName() != QLatin1String("qt_toolbar_ext_button"))
                    b->setIconSize(size);
    // the boxes: the program's font times the size's factor (the same for every bar, so that a row keeps one height)
    QFont font = QApplication::font();
    if (font.pointSizeF() > 0)
        font.setPointSizeF(font.pointSizeF() * toolbars::boxFontFactor(side));
    QList<QWidget *> boxes = {m_styleCombo, m_fontCombo, m_sizeSpin, m_lineCombo, m_quickSearch, m_profileButton};
    if (QAction *tp = m_barItems.value(QStringLiteral("themePicker")))
        if (auto *wa = qobject_cast<QWidgetAction *>(tp))
            boxes << wa->defaultWidget();
    for (QWidget *w : std::as_const(boxes))
        if (w)
            w->setFont(font);
}

// What the size commands do: the size is kept (per device) and shown on every bar at once
void MainWindow::setToolbarSize(int side)
{
    AppSettings &s = AppSettings::instance();
    if (s.toolbarIconSize == side)
        return;
    s.toolbarIconSize = side;
    s.save();
    s.notifyChanged();
    applyToolbarSize();
}

// 0.91.0: the standard places: Main, Themes, Search, Tools in the first row at the top; Style and Font, Character and
// Alignment, Paragraph and Insert and the icon bar in the second. Also what View > Toolbars > Reset Toolbar Places does.
void MainWindow::placeToolBars()
{
    QList<QToolBar *> all;
    for (toolbars::Bar b : toolbars::allBars()) {
        all << m_bars[int(b)];
        if (b == toolbars::Bar::Themes)
            all << m_profileBar;
        if (b == toolbars::Bar::Tools)
            all << m_readAloudBar; // 0.99.0 (item 114): the end of the first row
    }
    all << m_iconBar << m_labelBar << m_statusesBar; // (0.103.1: Status after Labels)
    // (the icon bar shows or not as it did: its switch is not set before the window's state was read)
    const bool iconBarShown = m_iconBar && !m_iconBar->isHidden();
    for (QToolBar *bar : std::as_const(all))
        if (bar) {
            removeToolBarBreak(bar);
            removeToolBar(bar); // (hides it)
        }
    for (QToolBar *bar : std::as_const(all)) {
        if (!bar)
            continue;
        if (bar == m_formatBar)
            addToolBarBreak(Qt::TopToolBarArea);
        addToolBar(Qt::TopToolBarArea, bar);
    }
    applyBarVisibility();
    if (m_iconBar)
        m_iconBar->setVisible(iconBarShown);
}

void MainWindow::resetToolbarPlaces()
{
    if (m_barDock)
        m_barDock->reset(); // the standard rows and order, no free space between the toolbars
    else
        placeToolBars();
    showStatusNote(tr("The toolbars are back in their standard places."), 5000);
}

// A bar shows when its row is switched on (Show Toolbar for Main, Themes, Search and Tools; Show Format Bar for the
// three format toolbars: layouts and Composition Mode use these two) and the bar itself is (AppSettings::toolbarHidden).
void MainWindow::applyBarVisibility()
{
    if (!a.contains(QStringLiteral("showToolbar")) || !a.contains(QStringLiteral("showFormatBar")))
        return;
    if (m_small) {
        // the small interface: the bars only stay away while it runs (their switches and places are not touched)
        for (toolbars::Bar bar : toolbars::allBars())
            if (m_bars[int(bar)])
                m_bars[int(bar)]->hide();
        for (QToolBar *bar : {m_profileBar, m_labelBar, m_statusesBar, m_readAloudBar})
            if (bar)
                bar->hide();
        return;
    }
    const AppSettings &s = AppSettings::instance();
    const bool mainRow = a[QStringLiteral("showToolbar")]->isChecked();
    const bool formatRow = a[QStringLiteral("showFormatBar")]->isChecked();
    m_applyingBars = true;
    for (toolbars::Bar b : toolbars::allBars()) {
        const bool row = toolbars::isFormatBar(b) ? formatRow : mainRow;
        const bool own = !s.toolbarHidden.contains(toolbars::barKey(b));
        if (QAction *one = a.value(toolbars::barCommand(b))) {
            one->setChecked(own);
            one->setEnabled(row); // a bar of a row that is switched off cannot show
        }
        if (QToolBar *bar = m_bars[int(b)])
            bar->setVisible(row && own);
    }
    // 0.95.0: the Profiles toolbar (first row) and the Labels toolbar (second row, as the icon bar: its own switch)
    for (auto [key, command, bar, inRow] :
         {std::tuple<QString, QString, QToolBar *, bool>{QStringLiteral("profiles"), QStringLiteral("showBarProfiles"), m_profileBar, mainRow},
          {QStringLiteral("labels"), QStringLiteral("showBarLabels"), m_labelBar, true},
          {QStringLiteral("status"), QStringLiteral("showBarStatus"), m_statusesBar, true}}) { // (0.103.1, item 227)
        const bool own = s.toolbarExtraShown.contains(key);
        if (QAction *one = a.value(command)) {
            one->setChecked(own);
            one->setEnabled(inRow);
        }
        if (bar)
            bar->setVisible(inRow && own);
    }
    // 0.99.0 (item 114): the Read Aloud toolbar (first row; shown at first on Linux and Windows, hidden on Android)
    if (QAction *one = a.value(QStringLiteral("showBarReadAloud"))) {
        const bool own = readaloud::Config::instance().get().barShown;
        one->setChecked(own);
        one->setEnabled(mainRow);
        if (m_readAloudBar)
            m_readAloudBar->setVisible(mainRow && own);
    }
    m_applyingBars = false;
}

// What a right-click on a toolbar (bar: its number) or on the free space beside the toolbars (bar < 0) offers.
void MainWindow::fillBarsMenu(QMenu *menu, int bar)
{
    // 0.99.0 (P13): the same groups as View > Toolbars
    for (const char *k : {"showToolbar", "showBarMain", "showBarThemes", "showBarProfiles", "showBarSearch", "showBarTools", "showBarReadAloud"})
        menu->addAction(a[QLatin1String(k)]);
    menu->addSeparator();
    for (const char *k : {"showFormatBar", "showBarStyle", "showBarCharacter", "showBarParagraph"})
        menu->addAction(a[QLatin1String(k)]);
    menu->addSeparator();
    menu->addAction(a[QStringLiteral("showIconBar")]);
    menu->addAction(a[QStringLiteral("showBarLabels")]);
    menu->addAction(a[QStringLiteral("showBarStatus")]); // 0.103.1 (item 227)
    menu->addSeparator();
    if (m_toolbarSizeMenu)
        menu->addAction(m_toolbarSizeMenu->menuAction()); // 0.99.0
    menu->addAction(m_handwriting->showButtonAction());   // 0.99.0 (item 112)
    // 0.105.0 (item 249): the toolbar the menu was opened on goes to another edge of the window (the drag does it too)
    GripBar *gb = bar >= 0 ? qobject_cast<GripBar *>(m_bars[bar]) : m_barsMenuFor;
    if (!gb) {
        QWidget *w = QApplication::widgetAt(QCursor::pos());
        while (w && !qobject_cast<GripBar *>(w))
            w = w->parentWidget();
        gb = qobject_cast<GripBar *>(w);
    }
    addBarPlaceMenu(menu, gb);
    menu->addAction(a[QStringLiteral("resetToolbarPlaces")]);
    menu->addSeparator();
    if (bar < 0)
        menu->addAction(a[QStringLiteral("customizeToolbars")]);
    else
        menu->addAction(a[QStringLiteral("customizeToolbars")]->icon(), tr("Customize This Toolbar…"), this,
                        [this, bar] { customizeToolbars(bar); });
    menu->addAction(a[QStringLiteral("customizeIconBar")]);
}

// 0.105.0 (item 249; 0.106.0, item 254: also the panes' sides, and also in the icon bar's own menu): the toolbar goes to another place
void MainWindow::addBarPlaceMenu(QMenu *menu, GripBar *gb)
{
    if (!gb || !m_barDock || m_barDock->edgeOf(gb->objectName()) < 0)
        return;
    {
        QMenu *place = menu->addMenu(tr("Place This Toolbar"));
        place->setObjectName(QStringLiteral("barPlaceMenu"));
        auto *group = new QActionGroup(place);
        const int now = m_barDock->edgeOf(gb->objectName());
        const struct
        {
            int edge;
            const char *name;
            QString text;
        } edges[] = {{barplaces::Top, "barPlaceTop", tr("At the Top")},
                     {barplaces::Left, "barPlaceLeft", tr("At the Left Edge")},
                     {barplaces::Right, "barPlaceRight", tr("At the Right Edge")},
                     {barplaces::Bottom, "barPlaceBottom", tr("At the Bottom")},
                     // 0.106.0 (item 254): at a pane's sides (the toolbar goes and hides with the pane)
                     {barplaces::BinderLeft, "barPlaceBinderLeft", tr("At the Binder's Left Side")},
                     {barplaces::BinderRight, "barPlaceBinderRight", tr("At the Binder's Right Side")},
                     {barplaces::EditorLeft, "barPlaceEditorLeft", tr("At the Editor's Left Side")},
                     {barplaces::EditorRight, "barPlaceEditorRight", tr("At the Editor's Right Side")},
                     {barplaces::InspectorLeft, "barPlaceInspectorLeft", tr("At the Inspector's Left Side")},
                     {barplaces::InspectorRight, "barPlaceInspectorRight", tr("At the Inspector's Right Side")}};
        for (const auto &e : edges) {
            if (e.edge == barplaces::BinderLeft)
                place->addSeparator();
            QAction *ac = place->addAction(e.text);
            ac->setObjectName(QLatin1String(e.name));
            ac->setData(e.edge); // (0.106.2, item 261: the line while it is pointed at)
            ac->setCheckable(true);
            ac->setChecked(e.edge == now);
            // a pane that is switched off has no sides to stand at
            if (barplaces::isPaneEdge(e.edge))
                ac->setEnabled(!paneWidget(barplaces::paneOf(e.edge))->isHidden() && m_barDock->sideBar(e.edge));
            group->addAction(ac);
            connect(ac, &QAction::triggered, this, [this, n = gb->objectName(), edge = e.edge] {
                if (m_barDock)
                    m_barDock->putAt(n, edge);
            });
        }
        // 0.106.2 (item 261): while a pane's side is pointed at in the menu, the line shows around that pane, as while a toolbar
        // is dragged there (260); the window's edges and the menu's end take it away
        connect(place, &QMenu::hovered, this, [this](QAction *ac) {
            if (!m_focusLine)
                return;
            const int edge = ac && ac->data().isValid() ? ac->data().toInt() : -1;
            m_focusLine->showPlace(edge >= 0 && barplaces::isPaneEdge(edge) && ac->isEnabled() ? m_paneFrames[barplaces::paneOf(edge)]
                                                                                                : nullptr);
        });
        connect(place, &QMenu::aboutToHide, this, [this] {
            if (m_focusLine)
                m_focusLine->showPlace(nullptr);
        });
    }
}

QMenu *MainWindow::createPopupMenu()
{
    // (Qt's own menu would switch the bars past their switches)
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("barsMenu"));
    fillBarsMenu(menu, -1);
    return menu;
}

// Navigate > Go To: the commands that move the active editor, then the binder
// as nested menus (a click loads the document into the active editor).
void MainWindow::fillGoToMenu(QMenu *menu)
{
    clearMenu(menu);
    menu->addAction(a[QStringLiteral("prevDoc")]);
    menu->addAction(a[QStringLiteral("nextDoc")]);
    menu->addAction(a[QStringLiteral("enclosingGroup")]);
    menu->addSeparator();
    if (!m_project) {
        menu->addAction(tr("No project is open"))->setEnabled(false);
        return;
    }
    std::function<void(QMenu *, BinderItem *)> fill = [&](QMenu *m, BinderItem *parent) {
        for (BinderItem *it : parent->children) {
            if (it == m_project->trash())
                continue;
            const QString title = QString(it->title.isEmpty() ? tr("Untitled") : it->title).replace(QLatin1Char('&'), QLatin1String("&&"));
            // look the item up again when chosen: an entry of a menu filled earlier must not
            // reach an item of a project closed since (crash in the system test's menu monkey, 0.64.2)
            auto go = [this, id = it->id] {
                if (!m_project || !m_active)
                    return;
                BinderItem *item = m_project->item(id);
                if (!item)
                    return;
                loadInPane(m_active, {item});
                m_active->focusEditor();
            };
            if (it->children.isEmpty()) {
                m->addAction(icons::forItem(m_project.get(), it), title, this, go);
            } else {
                QMenu *sub = m->addMenu(icons::forItem(m_project.get(), it), title);
                // a group opens itself through its first entry
                sub->addAction(icons::forItem(m_project.get(), it), title, this, go);
                sub->addSeparator();
                fill(sub, it);
            }
        }
    };
    fill(menu, m_project->root());
}

// Documents can be dropped on two buttons of the toolbar: on Quick Reference
// (each one opens in a panel of its own) and on Bookmarks (added to the
// project bookmarks). The buttons are made anew when the bars are rebuilt.
void MainWindow::installToolbarDropTargets()
{
    auto holdsDocuments = [this](const QMimeData *md) {
        return m_project && !BinderModel::itemsFromMime(md, m_project.get()).isEmpty();
    };
    QList<QWidget *> quickRefButtons;
    for (QToolBar *bar : m_bars)
        if (bar)
            if (QWidget *w = bar->widgetForAction(a[QStringLiteral("quickRef")]))
                quickRefButtons << w;
    for (QWidget *w : quickRefButtons) {
        if (dnd::DropTarget::installedOn(w))
            continue;
        w->setToolTip(tr("Open as Quick Reference (documents dropped here open in panels of their own)"));
        new dnd::DropTarget(w, holdsDocuments, [this](const QMimeData *md, const QPoint &, Qt::KeyboardModifiers) {
            const QList<BinderItem *> items = BinderModel::itemsFromMime(md, m_project.get());
            // after the drag has ended: opening windows inside a drop confuses some desktops
            QTimer::singleShot(0, this, [this, items] {
                int n = 0;
                for (BinderItem *it : items)
                    if (QuickRefWindow *qr = openQuickReference(it))
                        qr->move(qr->pos() + QPoint(28 * n, 28 * n)), ++n; // side by side, not exactly on top of each other
            });
        });
    }
    if (auto *bm = findChild<QToolButton *>(QStringLiteral("bookmarksButton")); bm && !dnd::DropTarget::installedOn(bm)) {
        bm->setToolTip(tr("Project bookmarks (documents dropped here are added)"));
        new dnd::DropTarget(bm, holdsDocuments, [this](const QMimeData *md, const QPoint &, Qt::KeyboardModifiers) {
            addToProjectBookmarks(BinderModel::itemsFromMime(md, m_project.get()));
        });
    }
}

void MainWindow::customizeToolbars(int bar)
{
    // (the bar's number: toolbars::Bar)
    ToolbarDialog dlg(this, bar >= 0 && bar < toolbars::BarCount ? toolbars::Bar(bar) : toolbars::Bar::Main);
    dlg.exec();
}

// ------------------------------------------------------------------ commands that come and go

void MainWindow::rebuildStyleActions()
{
    for (QAction *old : m_styleActions) {
        removeAction(old);
        delete old;
    }
    m_styleActions.clear();
    commands::removeDynamic(QStringLiteral("style:"));
    const Formatting f = m_project ? m_project->formatting : Formatting();
    auto make = [this](const QString &name, const QString &text, const QKeySequence &standard) {
        auto *ac = new QAction(text, this);
        ac->setObjectName(QStringLiteral("style:") + name);
        ac->setData(name);
        ac->setShortcut(standard);
        undonames::nameStepsOf(ac);
        connect(ac, &QAction::triggered, this, [this, name] {
            if (TextEditor *e = editor()) {
                e->applyStyle(name);
                updateFormatBar();
            }
        });
        addAction(ac);
        m_styleActions << ac;
        commands::add(ac, tr("Styles"), QString(), true);
    };
    make(QString(), tr("No Style"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_0));
    // 0.90.1 (the usability review of 0.90.0, UR-07): Ctrl+Alt+4 ... 9 for the first six styles of the style list
    // (Format > Style > Customize Style List) that have no shortcut of their own (No Style 0, the headings 1 to 3)
    QMap<QString, QKeySequence> listKeys;
    {
        int key = 4;
        for (const stylelist::Entry &e : stylelist::all(m_project.get())) {
            if (key > 9)
                break;
            if (!e.shown || e.name.isEmpty() || e.name == QLatin1String("Heading 1") || e.name == QLatin1String("Heading 2")
                || e.name == QLatin1String("Heading 3"))
                continue;
            listKeys.insert(e.name, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key(Qt::Key_0 + key++)));
        }
    }
    for (const Style &s : styles::sheet(f).styles) {
        QKeySequence standard = listKeys.value(s.name);
        for (int level = 1; level <= 3; ++level)
            if (s.name == QStringLiteral("Heading %1").arg(level))
                standard = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key(Qt::Key_0 + level));
        make(s.name, styles::marker(s) + s.name, standard);
    }
    commands::apply();
    for (QuickRefWindow *qr : quickRefWindows())
        shareShortcuts(qr); // the new style commands answer to their shortcuts there as well
    if (m_composition)
        shareShortcuts(m_composition);
}

void MainWindow::rebuildLayoutActions()
{
    for (QAction *old : m_layoutActions) {
        removeAction(old);
        delete old;
    }
    m_layoutActions.clear();
    commands::removeDynamic(QStringLiteral("layout:"));
    if (m_layoutMenu) {
        m_layoutMenu->clear();
        // 0.93.0: where the binder, the editor and the inspector sit, by the window's shape
        m_layoutMenu->addSection(tr("Upright window"));
        for (const char *k : {"layoutEditorMiddle", "layoutEditorBottom", "", "layoutBinderLeft", "layoutBinderRight"}) {
            if (!*k)
                m_layoutMenu->addSeparator();
            else
                m_layoutMenu->addAction(a[QLatin1String(k)]);
        }
        m_layoutMenu->addSection(tr("Wide window"));
        for (const char *k : {"layoutOrderBEI", "layoutOrderBIE", "layoutOrderEBI", "layoutOrderEIB", "layoutOrderIBE", "layoutOrderIEB",
                              "", "layoutReset"}) {
            if (!*k)
                m_layoutMenu->addSeparator();
            else
                m_layoutMenu->addAction(a[QLatin1String(k)]);
        }
        m_layoutMenu->addSection(tr("Saved layouts")); // 0.94.0 (before: Window > Layouts)
    }
    layouts::Kind last = layouts::Kind::BuiltIn;
    for (const layouts::Layout &l : layouts::available()) {
        auto *ac = new QAction(QString(l.name).replace(QLatin1Char('&'), QLatin1String("&&")), this);
        ac->setObjectName(QStringLiteral("layout:") + l.id);
        ac->setToolTip(l.description);
        const QString id = l.id;
        connect(ac, &QAction::triggered, this, [this, id] { applyLayoutById(id); });
        addAction(ac);
        m_layoutActions << ac;
        commands::add(ac, tr("Layouts"), QString(), true);
        if (m_layoutMenu) {
            if (l.kind != last)
                m_layoutMenu->addSeparator();
            m_layoutMenu->addAction(ac);
        }
        last = l.kind;
    }
    if (m_layoutMenu) {
        m_layoutMenu->addSeparator();
        m_layoutMenu->addAction(a[QStringLiteral("layoutSave")]);
        m_layoutMenu->addAction(a[QStringLiteral("layoutManage")]);
        m_layoutMenu->setToolTipsVisible(true);
    }
}

// ------------------------------------------------------------------ layouts

static QString viewName(ViewMode m)
{
    switch (m) {
    case ViewMode::Corkboard: return QStringLiteral("corkboard");
    case ViewMode::Outliner: return QStringLiteral("outliner");
    case ViewMode::Single:
    case ViewMode::Combined: return QStringLiteral("text");
    default: return QStringLiteral("keep");
    }
}

QVariantMap MainWindow::captureLayout(bool withWindowSize) const
{
    auto share = [](double v) { return std::round(v * 1000.0) / 1000.0; };
    QVariantMap st;
    const bool binder = a[QStringLiteral("showBinder")]->isChecked();
    const bool inspector = a[QStringLiteral("showInspector")]->isChecked();
    st[QStringLiteral("binder")] = binder;
    st[QStringLiteral("collections")] = m_binder->collectionsVisible();
    st[QStringLiteral("inspector")] = inspector;
    st[QStringLiteral("inspectorTab")] = m_inspector->currentTab();
    st[QStringLiteral("toolbar")] = a[QStringLiteral("showToolbar")]->isChecked();
    st[QStringLiteral("formatBar")] = a[QStringLiteral("showFormatBar")]->isChecked();
    st[QStringLiteral("iconBar")] = a[QStringLiteral("showIconBar")]->isChecked();
    st[QStringLiteral("ruler")] = AppSettings::instance().showRuler;
    const QList<int> sizes = paneSizes(); // by pane (binder, editor, inspector), whatever the shape of the window
    const double total = qMax(1, sizes.value(0) + sizes.value(1) + sizes.value(2));
    if (binder && sizes.value(0) > 0)
        st[QStringLiteral("binderShare")] = share(sizes.value(0) / total);
    if (inspector && sizes.value(2) > 0)
        st[QStringLiteral("inspectorShare")] = share(sizes.value(2) / total);
    const bool split = isSplit();
    st[QStringLiteral("split")] = !split                                             ? QStringLiteral("none")
                                  : m_editorSplit->orientation() == Qt::Horizontal ? QStringLiteral("vertical")
                                                                                   : QStringLiteral("horizontal");
    if (split) {
        const QList<int> es = m_editorSplit->sizes();
        if (es.value(0) + es.value(1) > 0)
            st[QStringLiteral("splitShare")] = share(double(es.value(0)) / (es.value(0) + es.value(1)));
    }
    QVariantList panes;
    for (int i = 0; i < (split ? 2 : 1); ++i) {
        const EditorPane *p = m_panes[i];
        QVariantMap pane;
        pane[QStringLiteral("view")] = viewName(p->mode());
        if (p->mode() == ViewMode::Corkboard)
            pane[QStringLiteral("cork")] = p->corkMode() == int(Corkboard::Mode::Freeform)       ? QStringLiteral("freeform")
                                           : p->corkMode() == int(Corkboard::Mode::LabelThreads) ? QStringLiteral("labels")
                                                                                                 : QStringLiteral("grid");
        if (p->selectionAffectsOther())
            pane[QStringLiteral("affectsOther")] = true;
        panes << pane;
    }
    st[QStringLiteral("panes")] = panes;
    st[QStringLiteral("binderAffects")] = m_binderAffects;
    st[QStringLiteral("active")] = split && m_active == m_panes[1] ? 1 : 0;
    if (withWindowSize) {
        QVariantMap win;
        win[QStringLiteral("maximized")] = isMaximized();
        win[QStringLiteral("width")] = normalGeometry().isValid() ? normalGeometry().width() : width();
        win[QStringLiteral("height")] = normalGeometry().isValid() ? normalGeometry().height() : height();
        st[QStringLiteral("window")] = win;
    }
    return st;
}

void MainWindow::applyLayout(const QVariantMap &st)
{
    if (st.isEmpty())
        return;
    auto flag = [&st](const char *key, bool fallback) { return st.value(QLatin1String(key), fallback).toBool(); };

    if (st.contains(QStringLiteral("window"))) {
        const QVariantMap win = st.value(QStringLiteral("window")).toMap();
        if (isFullScreen())
            a[QStringLiteral("fullScreen")]->setChecked(false);
        if (win.value(QStringLiteral("maximized")).toBool()) {
            showMaximized();
        } else {
            showNormal();
            const int w = win.value(QStringLiteral("width")).toInt(), h = win.value(QStringLiteral("height")).toInt();
            if (w >= 400 && h >= 300)
                resize(w, h);
        }
    }

    a[QStringLiteral("showToolbar")]->setChecked(flag("toolbar", true));
    a[QStringLiteral("showFormatBar")]->setChecked(flag("formatBar", true));
    a[QStringLiteral("showIconBar")]->setChecked(flag("iconBar", true));
    if (st.contains(QStringLiteral("ruler")))
        a[QStringLiteral("showRuler")]->setChecked(flag("ruler", true));
    const bool binder = flag("binder", true);
    const bool inspector = flag("inspector", a[QStringLiteral("showInspector")]->isChecked());
    a[QStringLiteral("showBinder")]->setChecked(binder);
    a[QStringLiteral("showInspector")]->setChecked(inspector);
    if (st.contains(QStringLiteral("collections")))
        a[QStringLiteral("showCollections")]->setChecked(flag("collections", false));
    const int tab = st.value(QStringLiteral("inspectorTab"), -1).toInt();
    if (inspector && tab >= 0 && tab <= int(Inspector::Objects))
        m_inspector->showTab(Inspector::Tab(tab));

    // editors
    const QString split = st.value(QStringLiteral("split"), QStringLiteral("none")).toString();
    if (split == QLatin1String("vertical"))
        setSplit(Qt::Horizontal, true);
    else if (split == QLatin1String("horizontal"))
        setSplit(Qt::Vertical, true);
    else
        setSplit(Qt::Vertical, false);

    // widths: shares of the window, so a layout fits small and large screens
    // (0.93.0: they are the wide shape's widths by pane; an upright window keeps them for when it is wide again)
    const QList<int> now = paneSizes();
    const int total = m_upright ? qMax(300, width()) : qMax(300, now.value(0) + now.value(1) + now.value(2));
    const int bw = binder ? int(total * qBound(0.05, st.value(QStringLiteral("binderShare"), 0.2).toDouble(), 0.6)) : 0;
    const int iw = inspector ? int(total * qBound(0.05, st.value(QStringLiteral("inspectorShare"), 0.22).toDouble(), 0.6)) : 0;
    {
        if (bw > 0)
            m_wideSizes[0] = bw;
        m_wideSizes[1] = qMax(100, total - bw - iw);
        if (iw > 0)
            m_wideSizes[2] = iw;
        if (!m_upright)
            applyPaneSizes();
    }
    if (isSplit()) {
        const QList<int> es = m_editorSplit->sizes();
        const int et = qMax(100, es.value(0) + es.value(1));
        const int first = int(et * qBound(0.1, st.value(QStringLiteral("splitShare"), 0.5).toDouble(), 0.9));
        m_editorSplit->setSizes({first, et - first});
    }

    const QVariantList panes = st.value(QStringLiteral("panes")).toList();
    for (int i = 0; i < 2; ++i) {
        EditorPane *p = m_panes[i];
        if (i >= panes.size() || !p->isVisible())
            continue;
        const QVariantMap pane = panes[i].toMap();
        const QString view = pane.value(QStringLiteral("view"), QStringLiteral("keep")).toString();
        const QString cork = pane.value(QStringLiteral("cork")).toString();
        if (!cork.isEmpty())
            p->setCorkMode(cork == QLatin1String("freeform") ? int(Corkboard::Mode::Freeform)
                           : cork == QLatin1String("labels") ? int(Corkboard::Mode::LabelThreads)
                                                             : int(Corkboard::Mode::Grid));
        p->setSelectionAffectsOther(pane.value(QStringLiteral("affectsOther")).toBool());
        if (!m_project || view == QLatin1String("keep"))
            continue;
        // the view groups open in from now on, and the view of what is shown now
        const bool media = p->mode() == ViewMode::Media || p->mode() == ViewMode::Empty;
        if (view == QLatin1String("text")) {
            p->setGroupMode(ViewMode::Combined);
            if (!media && (p->mode() == ViewMode::Corkboard || p->mode() == ViewMode::Outliner))
                p->setViewMode(p->isGroup() ? ViewMode::Combined : ViewMode::Single);
        } else {
            const ViewMode wanted = view == QLatin1String("outliner") ? ViewMode::Outliner : ViewMode::Corkboard;
            p->setGroupMode(wanted);
            if (!media && p->isGroup())
                p->setViewMode(wanted);
        }
    }

    setBinderAffects(st.value(QStringLiteral("binderAffects"), QStringLiteral("current")).toString());
    if (isSplit())
        setActivePane(m_panes[st.value(QStringLiteral("active")).toInt() == 1 ? 1 : 0]);
    updateActions();
    refreshInspector();
    if (m_active && m_project)
        m_active->focusEditor();
}

bool MainWindow::applyLayoutById(const QString &id)
{
    layouts::Layout l;
    if (!layouts::load(id, &l))
        return false;
    applyLayout(l.state);
    return true;
}

void MainWindow::saveLayoutAs()
{
    QDialog ask(this);
    ask.setWindowTitle(tr("Save Current Layout"));
    auto *v = new QVBoxLayout(&ask);
    v->addWidget(new QLabel(tr("Name of the layout:"), &ask));
    auto *name = new QLineEdit(layouts::uniqueName(tr("My Layout")), &ask);
    name->setMinimumWidth(320);
    v->addWidget(name);
    auto *size = new QCheckBox(tr("Also remember the size of the window"), &ask);
    v->addWidget(size);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &ask);
    v->addWidget(box);
    connect(box, &QDialogButtonBox::accepted, &ask, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &ask, &QDialog::reject);
    name->selectAll();
    while (ask.exec() == QDialog::Accepted) {
        QString err;
        if (!layouts::saveUser(name->text(), captureLayout(size->isChecked()), &err).isEmpty())
            return;
        QMessageBox::warning(this, tr("Save Current Layout"), err);
    }
}

void MainWindow::manageLayouts()
{
    LayoutsDialog dlg([this](bool withWindowSize) { return captureLayout(withWindowSize); },
                      [this](const QVariantMap &st) { applyLayout(st); }, this);
    dlg.exec();
}

// ------------------------------------------------------------------ binder selection, quick reference windows

EditorPane *MainWindow::binderTarget() const
{
    const bool split = isSplit();
    EditorPane *target = m_active;
    if (split && m_binderAffects == QLatin1String("first"))
        target = m_panes[0];
    else if (split && m_binderAffects == QLatin1String("second"))
        target = m_panes[1];
    else if (split && m_binderAffects == QLatin1String("other"))
        target = otherPane(m_active);
    if (target->isLocked()) {
        // a locked editor stays as it is; with "current editor" the other one takes the click
        if (m_binderAffects != QLatin1String("current"))
            return nullptr;
        EditorPane *o = otherPane(target);
        return (o && o->isVisible() && !o->isLocked()) ? o : nullptr;
    }
    return target;
}

void MainWindow::setBinderAffects(const QString &mode)
{
    QString m = mode;
    if (m != QLatin1String("first") && m != QLatin1String("second") && m != QLatin1String("other"))
        m = QStringLiteral("current");
    m_binderAffects = m;
    for (QAction *ac : m_affectsGroup->actions())
        ac->setChecked(ac->data().toString() == m);
}

void MainWindow::applyQuickRefFloating()
{
    const bool on = AppSettings::instance().floatQuickRef;
    for (QWidget *w : QApplication::topLevelWidgets())
        if (auto *qr = qobject_cast<QuickRefWindow *>(w))
            qr->setFloating(on);
}

} // namespace qb
