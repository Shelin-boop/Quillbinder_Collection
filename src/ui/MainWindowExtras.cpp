// Additions of 0.17 to the main window: Format > Font, Documents > Change
// Icon (the whole icon set, recent icons, Icon from Text, Manage Icons), the
// icon bar, the two color buttons of the format bar, Help > Troubleshooting and Development > Developer Guide.
#include "core/SeriesPlaces.h"
#include "ui/SeriesUi.h"
#include "ui/ManualWindow.h"
#include "ui/GripBar.h"
#include "ui/MenuClear.h"
#include "ui/DecryptCopyDialog.h"
#include "ui/EncryptionGuide.h"
#include "ui/NasGuide.h"
#include "ui/ObjectsUi.h"
#include "ui/Inspector.h"
#include "ui/ProjectCheckDialog.h"
#include "AppInfo.h"
#include "core/Backup.h"
#include "core/IconCatalog.h"
#include "core/ItemIcons.h"
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "ui/MindMapHelp.h"
#include "ui/UpdateChecker.h"
#include "ui/CompareDialog.h"
#include "import/Compare.h"
#include "ui/AppSettings.h"
#include "ui/ColorPickButton.h"
#include "ui/EditorPane.h"
#include "ui/CommandFinder.h"
#include <QTimer>
#include "ui/OptionsDialog.h"
#include "ui/FontInstall.h"
#include "ui/IconDialogs.h"
#include "ui/MainWindow.h"
#include "ui/UndoNames.h"
#include "ui/NoteFormatTarget.h"
#include "ui/TextEditor.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QPushButton>
#include <QDesktopServices>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QTextBlock>
#include <QTextBrowser>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace qb {

void MainWindow::createExtraActions()
{
    auto act = [this](const QString &key, const QString &text, const QString &icon = QString()) {
        auto *ac = new QAction(text, this);
        ac->setObjectName(key);
        QString plain = text;
        plain.remove(QLatin1Char('&'));
        if (plain.endsWith(QChar(0x2026)))
            plain.chop(1);
        ac->setIconText(plain);
        if (!icon.isEmpty())
            ac->setIcon(icons::action(icon));
        undonames::nameStepsOf(ac); // 0.90.1 (UR-12): the undo step it makes is named after it
        a.insert(key, ac);
        addAction(ac);
        return ac;
    };
    // ---- Format > Font (0.94.0; before: Format > Font)
    connect(act(QStringLiteral("installFonts"), tr("I&nstall Font Files…"), QStringLiteral("font")), &QAction::triggered, this,
            [this] { installFonts(); });
    connect(act(QStringLiteral("fontFolder"), tr("&Open Font Folder"), QStringLiteral("folder-open")), &QAction::triggered, this, [] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(fontinstall::userFontDir()));
    });
    connect(act(QStringLiteral("fontManager"), tr("Open Font Manager of &the Desktop"), QStringLiteral("preferences-desktop-font")),
            &QAction::triggered, this, [this] {
                QString which;
                if (!fontinstall::openFontManager(&which))
                    QMessageBox::information(this, tr("Font Manager"),
                                             tr("No font manager was found on this computer (KDE: System Settings > Text & Fonts > "
                                                "Font Management; or the package “font-manager”).\n\nFonts can be installed here with "
                                                "Format > Font > Install Font Files, or by copying them into:\n%1")
                                                 .arg(fontinstall::userFontDir()));
            });
    connect(act(QStringLiteral("reloadFonts"), tr("&Reload Font List"), QStringLiteral("view-refresh")), &QAction::triggered, this, [this] {
        const QStringList fresh = fontinstall::reload();
        QMessageBox::information(this, tr("Fonts"),
                                 fresh.isEmpty() ? tr("No new fonts were found in your font folders.\n(Fonts installed for all users need "
                                                      "a restart of the program.)")
                                                 : tr("New fonts in the font lists:\n%1").arg(fresh.join(QStringLiteral(", "))));
    });
    // ---- icons
    connect(act(QStringLiteral("resetIcon"), tr("&Reset Icon to Default")), &QAction::triggered, this, [this] { setIconFor(QString()); });
    connect(act(QStringLiteral("iconFromText"), tr("Icon From &Text…")), &QAction::triggered, this, [this] {
        if (!m_project)
            return;
        IconFromTextDialog dlg(m_project.get(), this);
        if (dlg.exec() == QDialog::Accepted)
            setIconFor(dlg.createdIcon());
    });
    connect(act(QStringLiteral("manageIcons"), tr("&Manage Icons…")), &QAction::triggered, this, [this] {
        if (!m_project)
            return;
        ManageIconsDialog dlg(m_project.get(), this);
        if (dlg.exec() == QDialog::Accepted && !dlg.chosen().isEmpty())
            setIconFor(dlg.chosen());
    });
    createProfileActions(); // 0.95.0: View > Profiles and the switches of the Profiles and Labels toolbars
    createReadAloudActions(); // 0.99.0 (item 114): the switch of the Read Aloud toolbar
    // ---- icon bar
    QAction *showBar = act(QStringLiteral("showIconBar"), tr("&Icon Bar"));
    showBar->setCheckable(true);
    connect(act(QStringLiteral("customizeIconBar"), tr("Choose Icons for the Icon &Bar…"), QStringLiteral("configure-toolbars")),
            &QAction::triggered, this, [this] { chooseIconBar(); });
    // ---- help
    connect(act(QStringLiteral("compareFile"), tr("Compare with &File…"), QStringLiteral("document-import")), &QAction::triggered, this,
            [this] { chooseCompareFile(); });
    a[QStringLiteral("compareFile")]->setToolTip(tr("Compare a Word or LibreOffice file with what Compile makes of the project, "
                                                   "and take the differences over to one side"));
    QAction *byChapter = act(QStringLiteral("compareByChapter"), tr("By &Chapter"));
    byChapter->setCheckable(true);
    byChapter->setChecked(AppSettings::instance().compareByChapter);
    connect(byChapter, &QAction::toggled, this, [](bool on) {
        AppSettings::instance().compareByChapter = on;
        AppSettings::instance().save();
    });
    QAction *stepByStep = act(QStringLiteral("compareStepByStep"), tr("&Step by Step"));
    stepByStep->setCheckable(true);
    stepByStep->setChecked(AppSettings::instance().compareStepByStep);
    connect(stepByStep, &QAction::toggled, this, [](bool on) {
        AppSettings::instance().compareStepByStep = on;
        AppSettings::instance().save();
    });
    connect(act(QStringLiteral("mindMapHelp"), tr("&Mind Map Help"), QStringLiteral("qb-mindmap")), &QAction::triggered, this,
            [this] { mindmaphelp::showHelp(this); });
    // 0.112.0: the server on a NAS, encryption, and the locks, step by step
    connect(act(QStringLiteral("nasGuide"), tr("NAS &Server and Encryption Guide"), QStringLiteral("lock")), &QAction::triggered, this, [this] { nasguide::show(this); });
    a[QStringLiteral("nasGuide")]->setToolTip(tr("Step by step: a server for your projects on your NAS, encryption with its keys, the locks of the server, and the "
                                                 "token (ESP32)"));
    // 0.113.0: what encryption does, and the way back: Decrypt a Project... (a link in the guide)
    connect(act(QStringLiteral("encryptionGuide"), tr("&Encryption of Projects"), QStringLiteral("lock")), &QAction::triggered, this,
            [this] { encryptionguide::show(this, [this] { decryptProject(); }); });
    a[QStringLiteral("encryptionGuide")]->setToolTip(tr("How encryption protects your projects, what to do when something is lost, and how to decrypt a project or a backup"));
    // 0.92.0: the check for updates. Switched off, the program contacts nothing.
    {
        m_updates = new UpdateChecker(this);
        QAction *atStart = act(QStringLiteral("updateCheckAuto"), tr("Check for Updates at Startup"));
        atStart->setCheckable(true);
        atStart->setChecked(m_updates->isEnabled());
        atStart->setToolTip(tr("Look once a day, at the program's start, whether a newer version of the program or of an "
                               "installed add-on exists. Nothing about you is sent; the server sees your computer's internet "
                               "address, as with every connection. Off: the program contacts nothing."));
        connect(atStart, &QAction::toggled, this, [this](bool on) { m_updates->setEnabled(on); });
        connect(m_updates, &UpdateChecker::enabledChanged, atStart, [atStart](bool on) {
            QSignalBlocker b(atStart);
            atStart->setChecked(on);
        });
        connect(act(QStringLiteral("updateCheckNow"), tr("Check for Updates Now")), &QAction::triggered, this,
                [this] { m_updates->checkNow(); });
    }
    // 0.94.0: Help > Find Command (no shortcut: Ctrl+Shift+P is the mind map's Page Setup)
    connect(act(QStringLiteral("findCommand"), tr("Find &Command…"), QStringLiteral("edit-find")), &QAction::triggered, this, [this] {
        auto *dlg = new CommandFinder(menuBar(), this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        // 0.109.0 (item 379): a setting: File > Options with its search filled
        connect(dlg, &CommandFinder::settingsSearch, this, [this](const QString &words) {
            QTimer::singleShot(0, this, [this, words] {
                OptionsDialog::setNextSearch(words);
                if (QAction *o = a.value(QStringLiteral("options")); o && o->isEnabled())
                    o->trigger();
            });
        });
        dlg->open();
    });
    connect(act(QStringLiteral("developerGuide"), tr("&Developer Guide: Updates and Add-ons"), QStringLiteral("help-about")),
            &QAction::triggered, this, [this] { showDeveloperGuide(); });
}

// ------------------------------------------------------------------ fonts

void MainWindow::createFontMenu(QMenu *fonts)
{
    fonts->addSeparator();
    for (const char *k : {"installFonts", "fontFolder", "fontManager", "", "reloadFonts"}) {
        if (!*k)
            fonts->addSeparator();
        else
            fonts->addAction(a[QLatin1String(k)]);
    }
}

void MainWindow::installFonts()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Install Font Files"), QDir::homePath(),
                                                            tr("Fonts (*.ttf *.otf *.ttc *.otc *.pfb *.pfa *.woff *.woff2 *.zip);;All files (*)"));
    if (files.isEmpty())
        return;
    const fontinstall::Result r = fontinstall::install(files);
    QString msg;
    if (!r.families.isEmpty())
        // W4b (portable): the fonts stay in the program's folder and are this program's only
        msg = tr("Installed for Quillbinder (in %1):\n%2\n\nThe fonts can be used at once. They stay in the program's folder: "
                 "other programs do not see them (to use them elsewhere too, install them with Windows: right-click the "
                 "font file > Install).")
                  .arg(QDir::toNativeSeparators(fontinstall::userFontDir()), r.families.join(QStringLiteral(", ")));
    else if (!r.installed.isEmpty())
        msg = tr("The files are in %1; no new font families came with them (they were installed already).").arg(fontinstall::userFontDir());
    if (!r.skipped.isEmpty())
        msg += (msg.isEmpty() ? QString() : QStringLiteral("\n\n")) + tr("Not installed:") + QStringLiteral("\n• ")
               + r.skipped.join(QStringLiteral("\n• "));
    QMessageBox::information(this, tr("Install Font Files"), msg);
}

// ------------------------------------------------------------------ icons

void MainWindow::rememberIcon(const QString &icon)
{
    if (icon.isEmpty())
        return;
    QStringList &rec = AppSettings::instance().recentIcons;
    rec.removeAll(icon);
    rec.prepend(icon);
    while (rec.size() > 5)
        rec.removeLast();
    AppSettings::instance().save();
}

void MainWindow::fillIconMenu(QMenu *menu)
{
    clearMenu(menu);
    const Project *p = m_project.get();
    menu->addAction(a[QStringLiteral("resetIcon")]);
    menu->addAction(a[QStringLiteral("iconFromText")]);
    menu->addAction(a[QStringLiteral("manageIcons")]);
    auto entry = [this, p](QMenu *m, const QString &id, const QString &text) {
        QAction *ac = m->addAction(icons::iconFor(p, id), QString(text).replace(QLatin1Char('&'), QLatin1String("&&")), this,
                                   [this, id] { setIconFor(id); });
        ac->setData(id);
        return ac;
    };
    // the icons chosen last
    QStringList recent;
    for (const QString &id : AppSettings::instance().recentIcons)
        if (!icons::isCustom(id) || icons::customNames(p).contains(icons::customName(id)))
            recent << id;
    if (!recent.isEmpty()) {
        menu->addSeparator();
        menu->addSection(tr("Recent"));
        for (const QString &id : recent)
            entry(menu, id, icons::label(id));
    }
    menu->addSeparator();
    for (const QString &g : icons::groups()) {
        QMenu *sub = menu->addMenu(icons::get(icons::groupIcon(g)), QObject::tr(g.toUtf8().constData()));
        sub->setObjectName(QStringLiteral("iconGroup_") + g);
        for (const icons::CatalogEntry &e : icons::inGroup(g))
            entry(sub, e.id, e.label);
    }
    menu->addSeparator();
    for (const icons::CatalogEntry &e : icons::inGroup(QString()))
        entry(menu, e.id, e.label);
    const QStringList own = icons::customNames(p);
    menu->addSeparator();
    if (!own.isEmpty()) {
        QMenu *sub = menu->addMenu(icons::get(QStringLiteral("qb-proofread")), tr("&Project Icons"));
        sub->setObjectName(QStringLiteral("iconGroup_Project"));
        for (const QString &n : own)
            entry(sub, QStringLiteral("custom:") + n, n);
    }
    QMenu *more = menu->addMenu(tr("More Icons (Desktop)"));
    more->setObjectName(QStringLiteral("iconGroup_More"));
    for (const icons::Choice &c : icons::customChoices())
        entry(more, c.name, c.label);
}

// ------------------------------------------------------------------ icon bar

QStringList MainWindow::iconBarIcons() const
{
    const AppSettings &s = AppSettings::instance();
    QStringList l = s.iconBarSet ? s.iconBar : ownStandardIconBar(); // (0.106.0, item 257: the profile's own standard set)
    while (l.size() > IconBarDialog::kMax)
        l.removeLast();
    return l;
}

void MainWindow::createIconBar()
{
    auto *iconBar = new GripBar(tr("Icon Bar"), this);
    m_iconBar = iconBar;
    m_iconBar->setObjectName(QStringLiteral("iconBar"));
    // 0.91.0: movable by its grip like the seven toolbars (top or bottom edge)
    m_iconBar->setMovable(true);
    m_iconBar->setFloatable(false);
    m_iconBar->setAllowedAreas(Qt::AllToolBarAreas); // (0.105.0, item 249)
    m_iconBar->setIconSize(QSize(20, 20));
    m_iconBar->setToolTip(tr("Icon Bar"));
    addToolBar(Qt::TopToolBarArea, m_iconBar);
    connect(a[QStringLiteral("showIconBar")], &QAction::toggled, m_iconBar, &QWidget::setVisible);
    m_iconBar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_iconBar, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QMenu menu;
        menu.addAction(a[QStringLiteral("customizeIconBar")]);
        menu.addAction(a[QStringLiteral("showIconBar")]);
        menu.addSeparator();
        addBarPlaceMenu(&menu, qobject_cast<GripBar *>(m_iconBar)); // (0.106.0: as on every toolbar)
        menu.addAction(a[QStringLiteral("resetToolbarPlaces")]);
        menu.exec(m_iconBar->mapToGlobal(pos));
    });
    rebuildIconBar();
}

void MainWindow::rebuildIconBar()
{
    if (!m_iconBar)
        return;
    m_iconBar->clear();
    const Project *p = m_project.get();
    // 1.0 (item 163): no word in front of the icons any more; the bar's tool tip names it (set in createIconBar)
    int n = 0;
    for (const QString &id : iconBarIcons()) {
        QAction *ac = m_iconBar->addAction(icons::iconFor(p, id), icons::label(id));
        ac->setObjectName(QStringLiteral("iconBar_") + id);
        ac->setToolTip(tr("Give the selected documents the icon “%1”").arg(icons::label(id)));
        ac->setData(id);
        ac->setEnabled(m_project != nullptr);
        connect(ac, &QAction::triggered, this, [this, id] { setIconFor(id); });
        ++n;
    }
    m_iconBar->addSeparator();
    // 0.103.1 (item 226): no Default Icon button any more (Reset Icon to Default is in the icon menus)
    m_iconBar->addAction(a[QStringLiteral("customizeIconBar")]);
    Q_UNUSED(n);
}

void MainWindow::chooseIconBar()
{
    IconBarDialog dlg(m_project.get(), iconBarIcons(), this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    AppSettings &s = AppSettings::instance();
    s.iconBar = dlg.icons();
    s.iconBarSet = true;
    s.save();
    rebuildIconBar();
    a[QStringLiteral("showIconBar")]->setChecked(true);
}

// ------------------------------------------------------------------ color buttons

void MainWindow::createColorButtons()
{
    AppSettings &s = AppSettings::instance();
    m_textColorBtn = new ColorPickButton(ColorPickButton::TextColor);
    m_textColorBtn->setColor(s.barTextColor);
    m_highlightBtn = new ColorPickButton(ColorPickButton::Highlight);
    m_highlightBtn->setColor(s.barHighlightColor);
    for (ColorPickButton *b : {m_textColorBtn, m_highlightBtn}) {
        auto *wa = new QWidgetAction(this);
        wa->setDefaultWidget(b);
        // they take the places of the commands of the same name in the format bar
        m_barItems.insert(b->kind() == ColorPickButton::TextColor ? QStringLiteral("textColor") : QStringLiteral("highlight"), wa);
        m_barButtons << b;
        connect(b, &ColorPickButton::applyColor, this, [this, b](const QColor &c) {
            AppSettings &st = AppSettings::instance();
            if (c.isValid()) { // the color used last is kept (0.115.0: taking a color away is not one)
                (b->kind() == ColorPickButton::TextColor ? st.barTextColor : st.barHighlightColor) = c;
                st.save();
            }
            if (NoteFormatTarget *nt = noteTargetNow()) { // 0.115.0: the notes of a mind map, as Format > Text Color (the button did nothing there)
                if (b->kind() == ColorPickButton::TextColor)
                    nt->noteFormatApply(c.isValid() ? QStringLiteral("textColor") : QStringLiteral("textColorAuto"), c);
                updateFormatBar();
                return;
            }
            if (ObjectTextEdit *o = objectTextTarget()) {
                // the text of an object (0.21.1)
                if (b->kind() == ColorPickButton::TextColor)
                    o->applyTextColor(c);
                else
                    o->applyHighlight(c);
                o->setFocus();
                updateFormatBar();
                return;
            }
            TextEditor *e = editor();
            if (!e)
                return;
            if (b->kind() == ColorPickButton::TextColor)
                e->applyTextColor(c);
            else
                e->applyHighlight(c);
            e->setFocus();
            updateFormatBar();
        });
    }
}

void MainWindow::updateColorButtons(const BarState *st)
{
    if (!m_textColorBtn || !m_highlightBtn)
        return;
    using Shown = ColorPickButton::Shown;
    const auto one = [](const QColor &c, bool several = false) { return several ? Shown::Several : c.isValid() ? Shown::One : Shown::Nothing; };
    QColor text, highlight;
    bool textMixed = false, highlightMixed = false;
    if (st) {
        text = st->textColor;
        highlight = st->highlight;
        textMixed = st->textColorMixed;
        highlightMixed = st->highlightMixed;
    } else if (NoteFormatTarget *nt = noteTargetNow()) {
        const NoteFormatState ns = nt->noteFormatState();
        text = ns.shownColor;
        textMixed = ns.textColorMixed;
    } else if (ObjectTextEdit *o = objectTextTarget()) {
        const QColor ink = o->palette().color(QPalette::Text), own = o->textColorAtCursor();
        text = own.isValid() ? own : ink;
        highlight = o->highlightAtCursor();
        // a selection with several colors
        const QTextCursor c = o->textCursor();
        bool first = true;
        for (QTextBlock b = o->document()->findBlock(c.selectionStart()); c.hasSelection() && b.isValid() && b.position() < c.selectionEnd(); b = b.next())
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                const QTextFragment fr = it.fragment();
                if (fr.position() + fr.length() <= c.selectionStart() || fr.position() >= c.selectionEnd())
                    continue;
                const QTextCharFormat f = fr.charFormat();
                const QColor fg = f.hasProperty(QTextFormat::ForegroundBrush) && !f.isAnchor() ? f.foreground().color() : ink;
                const QColor bg = f.hasProperty(QTextFormat::BackgroundBrush) ? f.background().color() : QColor();
                if (first) {
                    text = fg;
                    highlight = bg;
                    first = false;
                }
                textMixed = textMixed || fg != text;
                highlightMixed = highlightMixed || bg != highlight;
            }
    }
    m_textColorBtn->setShown(one(text, textMixed), text);
    m_highlightBtn->setShown(one(highlight, highlightMixed), highlight);
    // like the commands of the same name: only where there is a text to color
    for (ColorPickButton *b : {m_textColorBtn, m_highlightBtn}) {
        const QString key = b->kind() == ColorPickButton::TextColor ? QStringLiteral("textColor") : QStringLiteral("highlight");
        const bool on = a[key]->isEnabled();
        if (QAction *wa = m_barItems.value(key))
            wa->setEnabled(on);
        b->setEnabled(on);
    }
}

// ------------------------------------------------------------------ help

void MainWindow::showDeveloperGuide()
{
    static QPointer<QDialog> win;
    if (!win) {
        win = new QDialog(this);
        win->setAttribute(Qt::WA_DeleteOnClose);
        win->setWindowTitle(tr("Developer Guide: Updates and Add-ons"));
        win->resize(860, 780);
        auto *l = new QVBoxLayout(win);
        auto *tb = new QTextBrowser(win);
        tb->setObjectName(QStringLiteral("developerGuide"));
        tb->setOpenExternalLinks(true);
        QFile f(QStringLiteral(":/docs/developer-guide.md"));
        f.open(QIODevice::ReadOnly);
        QString text = QString::fromUtf8(f.readAll());
        text.replace(QLatin1String("{{APP}}"), QLatin1String(QB_APP_NAME))
            .replace(QLatin1String("{{VERSION}}"), QLatin1String(QB_APP_VERSION))
            .replace(QLatin1String("{{RUNTIME}}"), QLatin1String(QB_RUNTIME_ID))
            .replace(QLatin1String("{{SUFFIX}}"), QLatin1String(QB_PROJECT_SUFFIX)) // (0.94.0: the moved part of the manual uses them)
            .replace(QLatin1String("{{FILE}}"), QLatin1String(QB_PROJECT_FILE_SUFFIX));
        text = applyLabel(text);
        tb->setMarkdown(escapePlaceholders(text));
        l->addWidget(tb);
    }
    win->show();
    win->raise();
}

// ------------------------------------------------------------------ compare and transfer (0.18)

void MainWindow::decryptProject()
{
    // (the project that is open: what was typed a moment ago belongs into the copy)
    const auto save = [this](const QString &folder) {
        if (m_project && QDir(m_project->folderPath()) == QDir(folder))
            manualSave();
    };
    DecryptCopyDialog dlg(this, save);
    if (m_project && m_project->isEncrypted())
        dlg.choose(m_project->folderPath());
    dlg.exec();
    if (const QString copy = dlg.projectToOpen(); !copy.isEmpty() && closeProject()) {
        openProject(copy);
        encryptionguide::close(); // (it is often where the button was, and would lie over the project)
    }
}

// Project > Series (0.116.0, core/Series.h)
void MainWindow::showSeries()
{
    if (!m_project)
        return;
    SeriesDialog dlg(m_project.get(), this);
    dlg.exec();
}

void MainWindow::beginSeries()
{
    Project *p = m_project.get();
    auto *x = new series::Exchange(p, p);
    connect(x, &series::Exchange::news, this, [this](const series::News &n) {
        if (const QString text = seriesui::newsText(n); !text.isEmpty())
            showMessage(text, n.two.isEmpty() && n.asked.isEmpty() ? 12000 : 30000, tr("Series..."), [this] { showSeries(); });
    });
    connect(x, &series::Exchange::copyFound, this, [this](const QString &) {
        showMessage(tr("This project and another one on this device are the same book of a series. Until you say which one counts, nothing is exchanged."), 30000,
                    tr("Series..."), [this] { showSeries(); });
    });
    x->begin();
}

// Project > Check and Clean Up... (0.114.0): ui/ProjectCheckDialog.h
void MainWindow::checkProject(bool cleanups)
{
    ProjectCheckDialog dlg(m_project.get(), AppSettings::instance().backupDir, this, [this] { manualSave(); });
    connect(&dlg, &ProjectCheckDialog::showDocument, this, &MainWindow::toolShowDocument);
    connect(&dlg, &ProjectCheckDialog::changed, this, [this] { m_inspector->refreshAll(); }); // (the snapshots of the document)
    connect(&dlg, &ProjectCheckDialog::newDocument, this, [this](const QString &title, const QString &text) {
        BinderItem *it = m_project->model()->createItem(m_project->research(), -1, ItemType::Text, title);
        if (!it)
            return;
        QTextCursor c(m_project->docs()->text(it->id));
        c.insertText(text);
        m_project->docs()->recount(it->id);
        m_project->notifyItemChanged(it);
        m_project->markIndexDirty();
        toolShowDocument(it->id);
    });
    if (cleanups)
        dlg.showCleanups();
    dlg.exec();
}

QString MainWindow::bringBackCutOffCleanup()
{
    const cleanup::Noted n = cleanup::cutOff(m_project->folderPath());
    if (n.first.isEmpty())
        return QString();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const cleanup::Report r = cleanup::undo(m_project.get(), n.first);
    QApplication::restoreOverrideCursor();
    m_inspector->refreshAll();
    if (r.ok && r.waiting > 0)
        return tr("A cleanup of this project was cut off before its end. Files that are back where they were: %1. The project is shared now, and files that belong to all devices stay aside for as long as it is: %2. They lie in: %3").arg(r.files).arg(r.waiting).arg(QDir::toNativeSeparators(n.first));
    if (r.ok)
        return tr("A cleanup of this project was cut off before its end. Every file is back where it was: %1.").arg(r.files);
    return tr("A cleanup of this project was cut off before its end, and not every file could be brought back yet. Quillbinder tries it again the next time the project opens. The files lie in: %1").arg(QDir::toNativeSeparators(n.first))
        + QStringLiteral("\n\n") + (r.left.isEmpty() ? QStringList{r.error} : r.left).mid(0, 5).join(QLatin1Char('\n'));
}

void MainWindow::askAboutOldCleanup()
{
    const cleanup::Noted n = cleanup::overdue(m_project->folderPath(), QDateTime::currentDateTime());
    if (n.first.isEmpty())
        return;
    QMessageBox box(QMessageBox::Question, tr("Clean Up"), tr("What the cleanup of this project put aside is older than %1 days. Do you still need it?").arg(cleanup::kDays), QMessageBox::NoButton, this);
    box.setObjectName(QStringLiteral("oldCleanupQuestion"));
    box.setInformativeText(tr("The files take up space in: %1\n\nNothing is deleted without your word.").arg(QDir::toNativeSeparators(n.first)));
    QPushButton *look = box.addButton(tr("Look at It..."), QMessageBox::AcceptRole);
    look->setObjectName(QStringLiteral("oldCleanupLook"));
    QPushButton *keep = box.addButton(tr("Keep It Another %1 Days").arg(cleanup::kDays), QMessageBox::RejectRole);
    keep->setObjectName(QStringLiteral("oldCleanupKeep"));
    box.setDefaultButton(keep);
    box.setEscapeButton(keep);
    box.exec();
    QString why;
    if (box.clickedButton() == look)
        checkProject(true);
    else if (!cleanup::keepLonger(n.first, QDateTime::currentDateTime(), &why))
        showStatusNote(why, 15000);
}

void MainWindow::chooseCompareFile()
{
    if (!m_project)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Compare with File"), AppSettings::instance().lastProjectDir,
        tr("Word and LibreOffice files (*.docx *.odt);;Other texts, read only (*.doc *.rtf *.txt *.md);;All files (*)"));
    if (!path.isEmpty())
        compareWithFile(path);
}

bool MainWindow::compareWithFile(const QString &path)
{
    if (!m_project)
        return false;
    compare::Result r;
    QString err;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = compare::compareWithFile(m_project.get(), path, &r, &err);
    QApplication::restoreOverrideCursor();
    if (!ok) {
        QMessageBox::warning(this, tr("Compare and Transfer"), tr("The file cannot be read.\n%1").arg(err));
        return false;
    }
    if (r.related < 65) {
        QMessageBox box(QMessageBox::Question, tr("Compare and Transfer"),
                        tr("Only %1 % of the text of \"%2\" is in what Compile makes of this project; 65 % are needed to "
                           "call them related.\n\nThe file may belong to another project, or Compile leaves out what the file "
                           "has (documents with Include in Compile switched off, another compile group).")
                            .arg(r.related)
                            .arg(QFileInfo(path).fileName()),
                        QMessageBox::Cancel, this);
        box.setObjectName(QStringLiteral("compareNotRelated"));
        QPushButton *any = box.addButton(tr("Compare Anyway"), QMessageBox::AcceptRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != any)
            return false;
    }
    CompareDialog dlg(m_project.get(), r, this);
    connect(&dlg, &CompareDialog::transferred, this, [this, &dlg](const compare::Report &rep) {
        QString text;
        if (!rep.writtenFile.isEmpty()) {
            text = tr("Written: %1\n\n%n change(s) (is|are) marked in it. Open it in Word or LibreOffice to accept or reject "
                      "each of them. The file you compared is unchanged.",
                      nullptr, rep.places)
                       .arg(QDir::toNativeSeparators(rep.writtenFile));
            if (dlg.result().fileKind != QLatin1String("docx"))
                text = tr("Written: %1\n\n%n change(s) (is|are) made in it (LibreOffice files get the changes directly, without "
                          "change marks). The file you compared is unchanged.",
                          nullptr, rep.places)
                           .arg(QDir::toNativeSeparators(rep.writtenFile));
        } else {
            text = tr("Taken into the project: %n place(s)", nullptr, rep.places) + QStringLiteral(" (")
                   + tr("%n document(s) changed", nullptr, rep.documentsChanged) + QStringLiteral(", ")
                   + tr("%n new", nullptr, rep.documentsAdded) + QStringLiteral(", ")
                   + tr("%n moved to the Trash", nullptr, rep.documentsTrashed) + QStringLiteral(").\n\n")
                   + tr("Every changed document has a snapshot from before (Documents > Snapshots).");
        }
        if (!rep.warnings.isEmpty())
            text += QStringLiteral("\n\n") + rep.warnings.join(QLatin1Char('\n'));
        QMessageBox box(QMessageBox::Information, tr("Compare and Transfer"), text, QMessageBox::Ok, this);
        box.setObjectName(QStringLiteral("compareReport"));
        QPushButton *open = nullptr;
        if (!rep.writtenFile.isEmpty())
            open = box.addButton(tr("Open the File"), QMessageBox::ActionRole);
        box.exec();
        if (open && box.clickedButton() == open)
            QDesktopServices::openUrl(QUrl::fromLocalFile(rep.writtenFile));
        refreshInspector();
    });
    dlg.exec();
    return true;
}

} // namespace qb

