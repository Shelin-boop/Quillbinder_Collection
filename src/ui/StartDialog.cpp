#include "ui/StartDialog.h"
#include "core/ItemIcons.h"
#include "core/Project.h"
#include "core/crypto/ProjectCrypto.h"
#include "ui/HintLabel.h"
#include "ui/PageDialogs.h"
#include "import/ScrivenerFormat.h"
#include "ui/AppSettings.h"

#include "AppInfo.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

#include <algorithm>

namespace qb {

static const char *kRecent = "__recent";
constexpr int kIsRecent = Qt::UserRole + 1;
constexpr int kMissing = Qt::UserRole + 2; // a recent project that is not there right now (item 190)
const QString kSuggested = QStringLiteral("*"); // the papers suggested for new projects, where they are not one plain paper

static bool isPreset(const QString &paper)
{
    const QList<PageSetup::Paper> papers = PageSetup::papers();
    return std::any_of(papers.cbegin(), papers.cend(), [&](const PageSetup::Paper &p) { return p.name == paper; });
}

// "A5", or the numbers of a size without a name
static QString paperName(const PageSetup &s) { return s.landscape || !isPreset(s.paper) ? paperText(s) : s.paper; }

// Whether a recent project can be opened right now (its drive is there, nobody moved it).
static bool recentThere(const QString &p)
{
    const QFileInfo fi(p);
    if (!fi.exists()) // the project file renamed inside its folder
        return fi.absoluteDir().exists() && !Project::resolveProjectFile(fi.absolutePath()).isEmpty();
    return !fi.isDir() || scrivener::isScrivenerPath(p) || !Project::resolveProjectFile(p).isEmpty();
}

// What Check and Clean Up says about the chosen project: whether it is encrypted, and what opens it
static QString whatOpens(const QString &p)
{
    const QString file = scrivener::isScrivenerPath(p) ? QString() : Project::resolveProjectFile(p);
    if (file.isEmpty())
        return QString();
    const QString folder = QFileInfo(file).absolutePath();
    switch (crypto::accessFor(folder)) {
    case crypto::Access::Plain: return QString();
    case crypto::Access::Ready: return StartDialog::tr("It is encrypted, and this device has access to it.");
    case crypto::Access::NoSecretKey:
    case crypto::Access::PublicKeyMissing:
        return crypto::settingsOf(folder).keySet.isEmpty() ? StartDialog::tr("It is encrypted. You are asked for your key next.")
                                                           : StartDialog::tr("It is encrypted. You are asked for the six words of its recovery sheet next.");
    default: return StartDialog::tr("It is encrypted. You are asked for what opens it next.");
    }
}

StartDialog::StartDialog(QWidget *parent, bool showRecentFirst, Mode mode) : QDialog(parent), m_mode(mode)
{
    const bool check = mode == Mode::Check;
    setObjectName(QStringLiteral("startDialog"));
    // 0.81.0 (audit of 0.80.0, S-07): Qt adds " — <program name>" to a title that does not end with it
    setWindowTitle(check ? tr("Check and Clean Up") : tr("Projects"));
    resize(860, 560);
    m_all = templates::all();

    auto *lay = new QVBoxLayout(this);
    if (check) {
        auto *which = new QLabel(tr("Which project? Quillbinder opens it and then shows what can be cleaned up. Nothing changes before you say so."), this);
        which->setObjectName(QStringLiteral("startCheckText"));
        which->setWordWrap(true);
        lay->addWidget(which);
    }
    auto *main = new QHBoxLayout;
    m_categories = new QListWidget(this);
    m_categories->setMaximumWidth(190);
    auto *recent = new QListWidgetItem(icons::action(QStringLiteral("document-open-recent")), tr("Recent Projects"));
    recent->setData(Qt::UserRole, QString::fromLatin1(kRecent));
    m_categories->addItem(recent);
    for (const QString &c : templates::categories()) {
        auto *li = new QListWidgetItem(icons::get(QStringLiteral("folder")), c);
        li->setData(Qt::UserRole, c);
        m_categories->addItem(li);
    }
    main->addWidget(m_categories);

    auto *right = new QVBoxLayout;
    m_templates = new QListWidget(this);
    m_templates->setViewMode(QListView::IconMode);
    m_templates->setIconSize(QSize(64, 64));
    m_templates->setGridSize(QSize(150, 110));
    m_templates->setResizeMode(QListView::Adjust);
    m_templates->setMovement(QListView::Static);
    m_templates->setWordWrap(true);
    right->addWidget(m_templates, 1);
    m_description = new QLabel(this);
    m_description->setWordWrap(true);
    m_description->setMinimumHeight(48);
    right->addWidget(m_description);
    m_missingRow = new QWidget(this);
    m_missingRow->setObjectName(QStringLiteral("recentMissing"));
    auto *mr = new QHBoxLayout(m_missingRow);
    mr->setContentsMargins(0, 0, 0, 0);
    auto *locate = new QPushButton(tr("Locate…"), m_missingRow);
    locate->setObjectName(QStringLiteral("recentLocate"));
    locate->setToolTip(tr("Show where the project is now"));
    auto *removeRecent = new QPushButton(tr("Remove from List"), m_missingRow);
    removeRecent->setObjectName(QStringLiteral("recentRemove"));
    removeRecent->setToolTip(tr("Take the project off this list; nothing on the drive changes"));
    for (QPushButton *b : {locate, removeRecent})
        b->setAutoDefault(false);
    mr->addWidget(locate);
    mr->addWidget(removeRecent);
    mr->addStretch(1);
    m_missingRow->hide();
    right->addWidget(m_missingRow);
    main->addLayout(right, 1);
    lay->addLayout(main, 1);

    auto *newProject = new QWidget(this); // (what only a new project needs)
    auto *nv = new QVBoxLayout(newProject);
    nv->setContentsMargins(0, 0, 0, 0);
    auto *form = new QHBoxLayout;
    form->addWidget(new QLabel(tr("Name:"), this));
    m_name = new QLineEdit(tr("My Project"), this);
    m_name->setObjectName(QStringLiteral("projectName"));
    form->addWidget(m_name, 1);
    form->addWidget(new QLabel(tr("Save in:"), this));
    m_location = new QLineEdit(newProjectFolder(), this);
    m_location->setObjectName(QStringLiteral("projectLocation"));
    form->addWidget(m_location, 2);
    auto *browse = new QPushButton(tr("Browse…"), this);
    form->addWidget(browse);
    form->addWidget(new QLabel(tr("Format:"), this));
    m_format = new QComboBox(this);
    m_format->setObjectName(QStringLiteral("projectFormat"));
    m_format->addItem(tr("%1 project").arg(QStringLiteral(QB_APP_NAME)));
    m_format->addItem(tr("Scrivener 3 project (.scriv)"));
    m_format->setToolTip(tr("Scrivener format: the project can be opened in Scrivener 3 as well (File > Save As)"));
    form->addWidget(m_format);
    nv->addLayout(form);
    // 0.112.0: the paper of the pages on the screen, compiled files, and the printer
    auto *paperRow = new QHBoxLayout;
    paperRow->addWidget(new QLabel(tr("Paper:"), this));
    m_paper = new QComboBox(this);
    m_paper->setObjectName(QStringLiteral("projectPaper"));
    const ProjectPapers standard = ProjectPapers::standard();
    if (!standard.same() || standard.formatSize)
        m_paper->addItem(tr("Page View %1, Compile %2, Printer %3")
                             .arg(paperName(standard.pages), standard.formatSize ? tr("as in the format") : paperName(standard.compiled),
                                  paperName(standard.printed)),
                         kSuggested);
    else if (standard.pages.landscape || !isPreset(standard.pages.paper))
        m_paper->addItem(paperText(standard.pages), kSuggested); // a size of the writer's own
    for (const PageSetup::Paper &p : PageSetup::papers())
        m_paper->addItem(paperText(PageSetup().onPaper(p.name)), p.name);
    selectSuggestedPaper();
    paperRow->addWidget(m_paper);
    auto *paperHint = new QLabel(tr("For the pages on the screen, compiled files, and the printer. Each of them can be changed later under "
                                    "File > Paper Size and Margins."),
                                 this);
    hintlabel::style(paperHint);
    paperRow->addWidget(paperHint, 1);
    nv->addLayout(paperRow);
    lay->addWidget(newProject);
    connect(m_paper, qOverload<int>(&QComboBox::activated), this, [this] { m_paperChosen = true; });
    // item 192: why Create cannot act
    m_hint = new QLabel(this);
    m_hint->setObjectName(QStringLiteral("startHint"));
    m_hint->setWordWrap(true);
    m_hint->hide();
    lay->addWidget(m_hint);

    auto *buttons = new QHBoxLayout;
    auto *open = new QPushButton(icons::action(QStringLiteral("document-open")), tr("Open Other…"), this);
    auto *import = new QPushButton(icons::action(QStringLiteral("document-import")), tr("Import Scrivener Project…"), this);
    buttons->addWidget(open);
    buttons->addWidget(import);
    buttons->addStretch(1);
    if (!check) { // (Android: two rows, because five buttons in one, in German, are as wide as a tablet that is held upright)
        lay->addLayout(buttons);
        buttons = new QHBoxLayout;
        buttons->addStretch(1);
    }
    auto *cancel = new QPushButton(tr("Cancel"), this);
    m_check = new QPushButton(icons::action(QStringLiteral("edit-find")), tr("Check and Clean Up"), this);
    m_check->setObjectName(QStringLiteral("startCheck"));
    m_check->setToolTip(tr("Opens the project and shows what can be cleaned up"));
    m_check->setAutoDefault(false);
    m_check->hide();
    m_create = new QPushButton(tr("Create"), this);
    m_create->setObjectName(QStringLiteral("startCreate"));
    m_create->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(m_check);
    buttons->addWidget(m_create);
    lay->addLayout(buttons);
    if (check)
        for (QWidget *w : {static_cast<QWidget *>(m_categories), newProject, static_cast<QWidget *>(import)})
            w->hide();
    connect(m_check, &QPushButton::clicked, this, [this] {
        const QListWidgetItem *li = m_templates->currentItem();
        if (!li || !li->data(kIsRecent).toBool() || li->data(kMissing).toBool())
            return;
        m_openPath = li->data(Qt::UserRole).toString();
        m_action = Action::Check;
        accept();
    });

    connect(m_categories, &QListWidget::currentRowChanged, this, [this](int r) {
        if (r >= 0)
            fillTemplates(m_categories->item(r)->data(Qt::UserRole).toString());
    });
    connect(m_templates, &QListWidget::currentRowChanged, this, &StartDialog::updateDescription);
    connect(m_templates, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *li) {
        if (li->data(kMissing).toBool())
            locateRecent();
        else
            m_create->click();
    });
    connect(locate, &QPushButton::clicked, this, &StartDialog::locateRecent);
    connect(removeRecent, &QPushButton::clicked, this, [this] {
        QListWidgetItem *li = m_templates->currentItem();
        if (!li || !li->data(kIsRecent).toBool())
            return;
        AppSettings::instance().removeRecent(li->data(Qt::UserRole).toString());
        const int row = m_templates->row(li);
        delete m_templates->takeItem(row);
        if (m_templates->count())
            m_templates->setCurrentRow(qMin(row, m_templates->count() - 1));
        updateDescription();
    });
    connect(m_name, &QLineEdit::textChanged, this, &StartDialog::updateCreate);
    connect(m_location, &QLineEdit::textChanged, this, &StartDialog::updateCreate);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Where should the project be saved?"), m_location->text());
        if (!d.isEmpty())
            m_location->setText(d);
    });
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_create, &QPushButton::clicked, this, [this] {
        QListWidgetItem *li = m_templates->currentItem();
        if (li && li->data(kIsRecent).toBool()) {
            if (li->data(kMissing).toBool())
                return;
            m_openPath = li->data(Qt::UserRole).toString();
            m_action = opens();
            accept();
            return;
        }
        if (!li || m_name->text().trimmed().isEmpty())
            return;
        AppSettings::instance().lastProjectDir = m_location->text();
        AppSettings::instance().save();
        m_action = Action::Create;
        accept();
    });
    connect(open, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, m_mode == Mode::Check ? tr("Check and Clean Up") : tr("Open Project"), m_location->text(),
                                                       tr("All projects (*%1 *.scrivx);;%2 projects (*%1);;Scrivener projects (*.scrivx)")
                                                           .arg(QLatin1String(QB_PROJECT_FILE_SUFFIX), QLatin1String(QB_APP_NAME)));
        if (f.isEmpty())
            return;
        m_openPath = f;
        m_action = opens();
        accept();
    });
    connect(import, &QPushButton::clicked, this, [this] {
        m_action = Action::ImportScrivener;
        accept();
    });

    const bool hasRecent = !AppSettings::instance().recentProjects.isEmpty();
    m_categories->setCurrentRow(check || (showRecentFirst && hasRecent) ? 0 : 1);
}

StartDialog::Action StartDialog::opens() const { return m_mode == Mode::Check ? Action::Check : Action::Open; }

void StartDialog::fillTemplates(const QString &category)
{
    m_templates->clear();
    if (category == QLatin1String(kRecent)) {
        m_create->setText(m_mode == Mode::Check ? tr("Check and Clean Up") : tr("Open"));
        for (const QString &p : AppSettings::instance().recentProjects) {
            // item 190: a project that is not there (its drive is unplugged) stays in the list and says so
            const bool there = recentThere(p);
            const QString name = Project::nameOf(p);
            auto *li = new QListWidgetItem(icons::get(QStringLiteral("view-pim-journal")), there ? name : tr("%1 (not available)").arg(name));
            li->setData(Qt::UserRole, p);
            li->setData(kIsRecent, true);
            li->setData(kMissing, !there);
            if (!there)
                li->setForeground(palette().brush(QPalette::Disabled, QPalette::Text));
            li->setToolTip(p);
            m_templates->addItem(li);
        }
    } else {
        m_create->setText(tr("Create"));
        for (const templates::Info &t : m_all) {
            if (t.category != category)
                continue;
            auto *li = new QListWidgetItem(icons::get(t.icon), t.name);
            li->setData(Qt::UserRole, t.id);
            li->setData(kIsRecent, false);
            m_templates->addItem(li);
        }
    }
    if (m_templates->count())
        m_templates->setCurrentRow(0);
    updateDescription();
}

void StartDialog::updateDescription()
{
    QListWidgetItem *li = m_templates->currentItem();
    const bool missing = li && li->data(kMissing).toBool();
    m_missingRow->setVisible(missing);
    updateCreate();
    updatePaper();
    if (!li) {
        m_description->setText(QString());
        return;
    }
    if (li->data(kIsRecent).toBool()) {
        m_description->setText(missing ? tr("This project is not there right now. If it is on a drive that is not connected, connect "
                                            "the drive and open this window again.")
                                             + QLatin1Char('\n') + QDir::toNativeSeparators(li->toolTip())
                                       : li->toolTip());
        if (const QString how = m_mode == Mode::Check && !missing ? whatOpens(li->data(Qt::UserRole).toString()) : QString(); !how.isEmpty())
            m_description->setText(li->toolTip() + QLatin1Char('\n') + how);
        return;
    }
    for (const templates::Info &t : m_all)
        if (t.id == li->data(Qt::UserRole).toString())
            m_description->setText(QStringLiteral("<b>%1</b><br>%2").arg(t.name.toHtmlEscaped(), t.description.toHtmlEscaped()));
}

// A template of the writer's own has its paper already: that one is suggested. The program's templates have none.
void StartDialog::updatePaper()
{
    if (!m_paper)
        return;
    const bool own = !selectedTemplate().zipPath.isEmpty();
    const int at = m_paper->findData(QString());
    if (own && at < 0) {
        m_paper->insertItem(0, tr("As in the template"), QString());
        if (!m_paperChosen)
            m_paper->setCurrentIndex(0);
    } else if (!own && at >= 0) {
        const bool wasShown = m_paper->currentIndex() == at;
        m_paper->removeItem(at);
        if (wasShown)
            selectSuggestedPaper();
    }
}

void StartDialog::selectSuggestedPaper()
{
    const int at = m_paper->findData(kSuggested);
    m_paper->setCurrentIndex(qMax(0, at >= 0 ? at : m_paper->findData(PageSetup::standard().paper)));
}

std::optional<ProjectPapers> StartDialog::papers() const
{
    const QString name = m_paper->currentData().toString();
    if (name.isEmpty())
        return std::nullopt;
    ProjectPapers out = ProjectPapers::standard();
    if (name != kSuggested)
        out.setAll(out.pages.onPaper(name));
    return out;
}

// Create and Open are on only when they can act, and the line above says what is missing (item 192).
void StartDialog::updateCreate()
{
    const QListWidgetItem *cat = m_categories->currentItem();
    const bool recent = cat && cat->data(Qt::UserRole).toString() == QLatin1String(kRecent);
    const QListWidgetItem *li = m_templates->currentItem();
    QString why;
    bool ok = li != nullptr;
    if (recent) {
        ok = ok && !li->data(kMissing).toBool();
        if (m_mode == Mode::Check && !m_templates->count())
            why = tr("There is no project in this list yet. Choose Open Other... and show where it is.");
    } else {
        if (!li)
            why = tr("Choose a template for the new project.");
        else if (m_name->text().trimmed().isEmpty())
            why = tr("Type a name for the new project.");
        else if (m_location->text().trimmed().isEmpty())
            why = tr("Choose the folder to save the new project in.");
        ok = why.isEmpty();
    }
    m_create->setEnabled(ok);
    m_check->setVisible(recent && m_mode == Mode::Projects);
    m_check->setEnabled(ok);
    m_create->setToolTip(why);
    m_hint->setText(why);
    m_hint->setVisible(!why.isEmpty());
}

// A recent project that is not where it was: the writer shows where it is now.
void StartDialog::locateRecent()
{
    QListWidgetItem *li = m_templates->currentItem();
    if (!li || !li->data(kIsRecent).toBool())
        return;
    const QString old = li->data(Qt::UserRole).toString();
    const QString f = QFileDialog::getOpenFileName(this, tr("Where is \"%1\" now?").arg(Project::nameOf(old)), m_location->text(),
                                                   tr("All projects (*%1 *.scrivx);;%2 projects (*%1);;Scrivener projects (*.scrivx)")
                                                       .arg(QLatin1String(QB_PROJECT_FILE_SUFFIX), QLatin1String(QB_APP_NAME)));
    if (f.isEmpty())
        return;
    QStringList &list = AppSettings::instance().recentProjects;
    if (const qsizetype at = list.indexOf(old); at >= 0) {
        list[at] = QFileInfo(f).absoluteFilePath();
        list.removeDuplicates();
        AppSettings::instance().save();
    }
    m_openPath = f;
    m_action = opens();
    accept();
}

templates::Info StartDialog::selectedTemplate() const
{
    QListWidgetItem *li = m_templates->currentItem();
    const QString id = li ? li->data(Qt::UserRole).toString() : QStringLiteral("blank");
    for (const templates::Info &t : m_all)
        if (t.id == id)
            return t;
    return m_all.first();
}

bool StartDialog::scrivenerFormat() const { return m_format && m_format->currentIndex() == 1; }

QString StartDialog::projectName() const { return m_name->text().trimmed(); }
QString StartDialog::newProjectFolder()
{
    const QString last = AppSettings::instance().lastProjectDir;
    return last.isEmpty() || !QDir(last).exists() ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) : last;
}

QString StartDialog::location() const { return m_location->text(); }

} // namespace qb
