#include "ui/ProjectCheckDialog.h"
#include "ui/ProjectCheckParts.h"

#include "AppInfo.h"
#include "core/Backup.h"
#include "core/DecryptCopy.h"
#include "core/Project.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "ui/AppSettings.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QMutex>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextBrowser>
#include <QThread>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <atomic>

namespace qb {

namespace pc = projectcheck;

using namespace checkparts;

ProjectCheckDialog::ProjectCheckDialog(Project *project, const QString &backupFolder, QWidget *parent, std::function<void()> before)
    : QDialog(parent), m_project(project), m_backupFolder(backupFolder.trimmed()), m_before(std::move(before))
{
    if (m_backupFolder.isEmpty()) {
        m_standardFolder = true;
        m_backupFolder = backup::defaultDirectory();
    }
    m_projectId = backup::projectId(m_project);
    setObjectName(QStringLiteral("projectCheckDialog"));
    setProperty("qbShrinks", true); // (Android: its lists get shorter, so it can stand above the keyboard; src/android/MobileRoom.cpp)
    setWindowTitle(tr("Check and Clean Up"));
    auto *outer = new QVBoxLayout(this);
    m_pages = new QStackedWidget(this);
    outer->addWidget(m_pages, 1);

    // ---- before the look
    auto *ask = new QWidget(m_pages);
    auto *v = new QVBoxLayout(ask);
    v->setContentsMargins(0, 0, 0, 0);
    v->addWidget(text(tr("Quillbinder reads the whole project, its snapshots, everything that was kept aside, and its backups. Then it shows you:"), ask, "checkIntro"));
    v->addWidget(text(tr("- which sentences stand only in an old copy and no longer in the project,\n"
                         "- what takes up space that nobody needs any more,\n"
                         "- whether every file of the project can be read."), ask, "checkIntroList"));
    auto *only = text(tr("It only looks. Nothing is changed, moved, or deleted, neither in the project nor in the backups."), ask, "checkOnlyLooks");
    QFont bold = only->font();
    bold.setBold(true);
    only->setFont(bold);
    v->addWidget(only);
    v->addWidget(text(tr("Afterward you can choose what goes. Before that, nothing happens by itself."), ask, "checkAfterward"));
    v->addSpacing(8);
    v->addWidget(text(tr("It looks here:"), ask, "checkWhereText"));
    m_where = new QListWidget(ask);
    m_where->setObjectName(QStringLiteral("checkWhere"));
    m_where->setWordWrap(true);
    v->addWidget(m_where, 1);
    auto *h = new QHBoxLayout;
    m_add = button(tr("Look in Another &Folder, Too..."), ask, "checkAddFolder");
    m_take = button(tr("&Remove From the List"), ask, "checkRemoveFolder");
    h->addWidget(m_add);
    h->addWidget(m_take);
    h->addStretch(1);
    v->addLayout(h);
    v->addWidget(text(tr("For example, the folder with the backups on your NAS, or a drive with old copies of the project. It is only read, and it does not become the folder for backups."), ask, "checkFolderText"));
    m_doing = text(QString(), ask, "checkDoing");
    m_doing->setTextInteractionFlags(Qt::NoTextInteraction);
    v->addWidget(m_doing);
    m_bar = new QProgressBar(ask);
    m_bar->setObjectName(QStringLiteral("checkProgress"));
    m_bar->hide();
    v->addWidget(m_bar);
    m_said = text(QString(), ask, "checkSaid");
    m_said->setStyleSheet(QStringLiteral("color: #c0392b;"));
    v->addWidget(m_said);
    m_pages->addWidget(ask);

    // ---- what it found
    auto *found = new QWidget(m_pages);
    auto *fv = new QVBoxLayout(found);
    fv->setContentsMargins(0, 0, 0, 0);
    m_tabs = new QTabWidget(found);
    m_tabs->setObjectName(QStringLiteral("checkTabs"));
    fv->addWidget(m_tabs);

    auto *over = new QWidget(m_tabs);
    auto *ov = new QVBoxLayout(over);
    m_head = text(QString(), over, "checkHead");
    ov->addWidget(m_head);
    m_areas = table(over, "checkAreas", {tr("In the project's folder"), tr("Number"), tr("Size"), tr("Suggestion")});
    ov->addWidget(m_areas, 1);
    m_what = text(QString(), over, "checkWhat");
    m_what->setMinimumHeight(3 * fontMetrics().lineSpacing());
    m_what->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    ov->addWidget(m_what);
    m_tabs->addTab(over, tr("Overview"));

    auto *old = new QWidget(m_tabs);
    auto *pv = new QVBoxLayout(old);
    m_passageHead = text(QString(), old, "checkPassageHead");
    pv->addWidget(m_passageHead);
    auto *ph = new QHBoxLayout;
    m_search = new QLineEdit(old);
    m_search->setObjectName(QStringLiteral("checkSearch"));
    m_search->setPlaceholderText(tr("Search in these passages"));
    m_search->setClearButtonEnabled(true);
    ph->addWidget(m_search, 1);
    pv->addLayout(ph);
    m_onlyNew = new QCheckBox(tr("Only passages without anything like them in the project"), old);
    m_onlyNew->setObjectName(QStringLiteral("checkOnlyNew"));
    m_onlyNew->setChecked(true);
    m_onlyNew->setToolTip(tr("The others are most likely an earlier wording of a sentence that is still there. This is a guess, so they are hidden and not left out."));
    m_snapshotsToo = new QCheckBox(tr("Also those that a snapshot of the project still has"), old);
    m_snapshotsToo->setObjectName(QStringLiteral("checkSnapshotsToo"));
    m_snapshotsToo->setChecked(true);
    m_keptToo = new QCheckBox(tr("Also those that a cleanup has kept in the project's collection"), old);
    m_keptToo->setObjectName(QStringLiteral("checkKeptToo"));
    m_keptToo->setChecked(true);
    pv->addWidget(m_onlyNew);
    pv->addWidget(m_snapshotsToo);
    pv->addWidget(m_keptToo);
    auto *split = new QSplitter(Qt::Vertical, old);
    split->setObjectName(QStringLiteral("checkSplit"));
    split->setChildrenCollapsible(false);
    m_findings = table(split, "checkFindings", {tr("Document"), tr("Last in the project"), tr("Words"), tr("Newest copy that has it")});
    m_text = new QTextBrowser(split);
    m_text->setObjectName(QStringLiteral("checkText"));
    m_text->setOpenLinks(false);
    split->addWidget(m_findings);
    split->addWidget(m_text);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 1);
    pv->addWidget(split, 1);
    auto *gh = new QHBoxLayout;
    m_goTo = button(tr("Show the &Document"), old, "checkGoTo");
    m_goTo->setToolTip(tr("Opens the document as it is now in the editor behind this window"));
    gh->addWidget(m_goTo);
    m_toNew = button(tr("Put It Into a &New Document"), old, "checkToNew");
    m_toNew->setToolTip(tr("Makes a new document with this passage in the folder for research. The collection keeps its own."));
    gh->addWidget(m_toNew);
    m_drop = button(tr("Delete From the &Collection..."), old, "checkDrop");
    gh->addWidget(m_drop);
    gh->addStretch(1);
    pv->addLayout(gh);
    m_tabs->addTab(old, tr("Old Passages"));

    auto *copies = new QWidget(m_tabs);
    auto *cv = new QVBoxLayout(copies);
    m_copiesHead = text(QString(), copies, "checkCopiesHead");
    cv->addWidget(m_copiesHead);
    m_copies = table(copies, "checkCopies", {tr("From"), tr("Size"), tr("Fonts in it"), tr("Other sentences"), tr("Suggestion"), tr("Name")});
    cv->addWidget(m_copies, 1);
    m_copyWhat = text(QString(), copies, "checkCopyWhat");
    m_copyWhat->setMinimumHeight(3 * fontMetrics().lineSpacing());
    m_copyWhat->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    cv->addWidget(m_copyWhat);
    auto *mh = new QHBoxLayout;
    m_more = button(tr("&Open More Backups..."), copies, "checkMore");
    m_more->setToolTip(tr("For backups whose key is not on this device: the six words of the recovery sheet, or the key file from before version 0.113"));
    mh->addWidget(m_more);
    mh->addStretch(1);
    cv->addLayout(mh);
    m_tabs->addTab(copies, tr("Backups and Copies"));

    auto *state = new QWidget(m_tabs);
    auto *sv = new QVBoxLayout(state);
    m_problemsHead = text(QString(), state, "checkProblemsHead");
    sv->addWidget(m_problemsHead);
    m_problems = table(state, "checkProblems", {tr("What"), tr("Document"), tr("File"), tr("Reason")});
    sv->addWidget(m_problems, 1);
    m_tabs->addTab(state, tr("Files"));
    m_pages->addWidget(found);
    makePages();

    // (Android: two rows, because six buttons in one are wider than a tablet that is held upright)
    auto *aside = new QDialogButtonBox(this), *buttons = new QDialogButtonBox(this);
    m_copyNumbers = aside->addButton(tr("Copy the &Numbers"), QDialogButtonBox::ActionRole);
    m_copyNumbers->setObjectName(QStringLiteral("checkCopyNumbers"));
    m_copyNumbers->setToolTip(tr("Copies the numbers of this list as text: sizes, counts, and dates, but no title, no name, and no sentence of yours"));
    m_saveNumbers = aside->addButton(tr("&Save the Numbers..."), QDialogButtonBox::ActionRole);
    m_saveNumbers->setObjectName(QStringLiteral("checkSaveNumbers"));
    m_saveNumbers->setToolTip(tr("Saves the same numbers as a small text file"));
    m_again = buttons->addButton(tr("Look &Again..."), QDialogButtonBox::ActionRole);
    m_again->setObjectName(QStringLiteral("checkAgain"));
    m_earlier = aside->addButton(tr("&Earlier Cleanups..."), QDialogButtonBox::ActionRole);
    m_earlier->setObjectName(QStringLiteral("checkEarlier"));
    m_earlier->setToolTip(tr("What was put aside: bring it back, or delete it for good"));
    m_back = buttons->addButton(tr("&Back"), QDialogButtonBox::ActionRole);
    m_back->setObjectName(QStringLiteral("checkBack"));
    m_clean = buttons->addButton(tr("Clean &Up..."), QDialogButtonBox::ActionRole);
    m_clean->setObjectName(QStringLiteral("checkCleanUp"));
    m_clean->setToolTip(tr("Choose what goes. Nothing happens before you say so on the next page."));
    m_start = buttons->addButton(tr("Clean &Up..."), QDialogButtonBox::ActionRole);
    m_start->setObjectName(QStringLiteral("cleanStart"));
    m_look = buttons->addButton(tr("&Look"), QDialogButtonBox::ActionRole);
    m_look->setObjectName(QStringLiteral("checkLook"));
    m_close = buttons->addButton(QDialogButtonBox::Close);
    m_close->setObjectName(QStringLiteral("checkClose"));
    outer->addWidget(aside);
    outer->addWidget(buttons);

    connect(m_add, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Look in Another Folder, Too"), m_places.isEmpty() ? backup::folderToLookIn(m_backupFolder) : m_places.last());
        if (!d.isEmpty())
            addPlace(d);
    });
    connect(m_take, &QPushButton::clicked, this, [this] {
        const int i = m_where->currentRow() - (m_where->count() - int(m_places.size()));
        if (i >= 0 && i < m_places.size())
            m_places.removeAt(i);
        showPlaces();
    });
    connect(m_where, &QListWidget::currentRowChanged, this, [this](int row) { m_take->setEnabled(!m_running && row >= m_where->count() - m_places.size() && row >= 0); });
    connect(m_look, &QPushButton::clicked, this, [this] { run(); });
    connect(m_again, &QPushButton::clicked, this, [this] { go(Start); });
    connect(m_earlier, &QPushButton::clicked, this, &ProjectCheckDialog::showCleanups);
    connect(m_back, &QPushButton::clicked, this, [this] { go(m_result.ok ? Found : Start); });
    connect(m_clean, &QPushButton::clicked, this, [this] {
        showChoices();
        go(Choose);
    });
    connect(m_start, &QPushButton::clicked, this, &ProjectCheckDialog::askAndCleanUp);
    connect(m_close, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_copyNumbers, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(numbers()); });
    connect(m_saveNumbers, &QPushButton::clicked, this, [this] {
        const QString name = QStringLiteral("Quillbinder numbers %1.txt").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm")));
        QString at = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
#ifdef Q_OS_ANDROID
        // (what Qt calls Documents is inside the app there, where no other program finds the file: it goes beside the projects)
        if (const QString projects = AppSettings::instance().lastProjectDir; !projects.isEmpty() && QFileInfo(projects).isDir())
            at = projects;
#endif
        const QString file = QFileDialog::getSaveFileName(this, tr("Save the Numbers"), QDir(at).filePath(name), tr("Text files (*.txt)"));
        QString why;
        if (!file.isEmpty() && !saveNumbers(file, &why))
            QMessageBox::warning(this, tr("Save the Numbers"), tr("The file could not be written: %1").arg(why));
    });
    connect(m_more, &QPushButton::clicked, this, &ProjectCheckDialog::askForMore);
    connect(m_areas, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *i) { m_what->setText(i ? i->data(0, Qt::ToolTipRole).toString() : QString()); });
    connect(m_copies, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *i) { m_copyWhat->setText(i ? i->data(0, Qt::ToolTipRole).toString() : QString()); });
    connect(m_findings, &QTreeWidget::currentItemChanged, this, [this] { showPassage(); });
    connect(m_search, &QLineEdit::textChanged, this, [this] { showPassages(); });
    connect(m_onlyNew, &QCheckBox::toggled, this, [this] { showPassages(); });
    connect(m_snapshotsToo, &QCheckBox::toggled, this, [this] { showPassages(); });
    connect(m_keptToo, &QCheckBox::toggled, this, [this] { showPassages(); });
    connect(m_drop, &QPushButton::clicked, this, &ProjectCheckDialog::dropKept);
    connect(m_toNew, &QPushButton::clicked, this, [this] {
        const pc::Finding *f = passage();
        if (!f)
            return;
        QStringList l;
        for (const pc::Passage &p : f->passages)
            l << p.text.trimmed();
        const QString title = f->title.trimmed().isEmpty() ? tr("Old passage") : f->title.trimmed();
        emit newDocument(tr("%1 (until %2)").arg(title, f->when.toString(QStringLiteral("yyyy-MM-dd"))), l.join(QStringLiteral("\n")));
        raise();
        activateWindow();
    });
    connect(m_goTo, &QPushButton::clicked, this, [this] {
        const pc::Finding *f = passage();
        if (!f)
            return;
        emit showDocument(f->id);
        raise(); // (the main window came to the front; this one still holds it)
        activateWindow();
    });
    showPlaces();
    go(Start);
    resize(820, 620);
}

ProjectCheckDialog::~ProjectCheckDialog() = default;

void ProjectCheckDialog::addPlace(const QString &path)
{
    const QString p = QDir::cleanPath(path);
    if (!m_places.contains(p) && p != QDir::cleanPath(m_backupFolder)) {
        m_places << p;
        if (QFileInfo(p).isFile())
            m_single << p;
    }
    showPlaces();
}

void ProjectCheckDialog::showPlaces()
{
    m_where->clear();
    m_where->addItem(tr("The project: %1").arg(QDir::toNativeSeparators(m_project->folderPath())));
    m_where->addItem((m_standardFolder ? tr("The folder for backups (the standard one, because no other is chosen): %1") : tr("The folder for backups: %1")).arg(QDir::toNativeSeparators(m_backupFolder)));
    for (const QString &p : std::as_const(m_places))
        m_where->addItem(m_single.contains(p) ? tr("The backup: %1").arg(QDir::toNativeSeparators(p)) : tr("The folder: %1").arg(QDir::toNativeSeparators(p)));
    m_take->setEnabled(false);
}

void ProjectCheckDialog::go(Page page)
{
    m_pages->setCurrentIndex(page);
    setRunning(false);
}

void ProjectCheckDialog::setRunning(bool on)
{
    m_running = on;
    m_stop = false;
    const int page = m_pages->currentIndex();
    m_add->setEnabled(!on);
    m_where->setEnabled(!on);
    m_take->setEnabled(false);
    m_look->setEnabled(!on);
    m_earlier->setEnabled(!on);
    // (the first button that shows is not always the one that Enter presses: only Look is, and nothing on the pages that change something)
    m_look->setVisible(page == Start);
    m_look->setDefault(!on && page == Start);
    m_earlier->setVisible(page == Found || (page == Start && !cleanup::asidesOf(m_project->folderPath(), m_projectId, {m_backupFolder}).isEmpty()));
    m_again->setVisible(page == Found);
    m_copyNumbers->setVisible(page == Found);
    m_saveNumbers->setVisible(page == Found);
    m_earlier->parentWidget()->setVisible(!m_earlier->isHidden()); // (their row takes no room when it is empty)
    m_clean->setVisible(page == Found);
    m_back->setVisible(page == Choose || page == Cleanups);
    m_start->setVisible(page == Choose);
    m_doing->setVisible(on);
    m_bar->setVisible(on);
    m_close->setText(on ? tr("Stop") : tr("Close"));
}

pc::Options ProjectCheckDialog::options()
{
    pc::Options o = pc::optionsFor(m_project, m_backupFolder);
    o.others = m_places;
    o.rings = m_rings;
    // (the key store answers in the window's thread; the look waits for it)
    o.unlock = [this](const QStringList &ids) {
        bool ok = false;
        QMetaObject::invokeMethod(this, [&] { ok = crypto::unlockForKeyIds(ids) || crypto::projectkeys::openForKeyIds(ids); }, Qt::BlockingQueuedConnection);
        return ok;
    };
    return o;
}

void ProjectCheckDialog::aside(const std::function<void()> &work, const std::function<void()> &tick)
{
    const std::unique_ptr<QThread> t(QThread::create(work));
    t->start();
    while (!t->wait(40)) {
        QApplication::processEvents();
        tick();
    }
}

bool ProjectCheckDialog::run()
{
    if (m_running)
        return false;
    m_said->clear();
    if (m_before)
        m_before();
    m_pages->setCurrentIndex(Start);
    setRunning(true);
    const pc::Options o = options();
    std::atomic<bool> stop{false};
    struct {
        QMutex lock;
        pc::Step step = pc::Step::Project;
        int done = 0, total = 0;
        QString what;
    } at;
    pc::Result r;
    aside([&] {
        r = pc::look(o, [&](pc::Step step, int done, int total, const QString &what) {
            const QMutexLocker g(&at.lock);
            at.step = step;
            if (done >= 0) {
                at.done = done;
                at.total = total;
                at.what = what;
            }
            return !stop.load();
        });
    }, [&] {
        stop = m_stop;
        const QMutexLocker g(&at.lock);
        m_bar->setMaximum(at.total);
        m_bar->setValue(at.done);
        m_doing->setText(m_stop ? tr("Stopping...")
                                : at.step == pc::Step::Project ? tr("Reading the project...")
                                : at.step == pc::Step::Copies ? tr("Looking for backups and copies...")
                                : at.total > 0 ? tr("Comparing copy %1 of %2: %3").arg(at.done + 1).arg(at.total).arg(QFileInfo(at.what).fileName())
                                               : tr("Comparing the snapshots and what was kept aside..."));
    });
    if (r.ok) {
        m_result = r;
        go(Found);
    } else {
        setRunning(false);
        m_said->setText(r.stopped ? tr("It was stopped before the end.") : r.error);
        return false;
    }
    showResult();
    return true;
}

void ProjectCheckDialog::reject()
{
    if (m_running) {
        m_stop = true;
        return;
    }
    QDialog::reject();
}

// ---------------------------------------------------------------------------------------------------------------------

namespace {

} // namespace

AreaText checkparts::textOf(const pc::AreaSum &s, const pc::Result &r)
{
    const QString stays = ProjectCheckDialog::tr("Stays"), goes = ProjectCheckDialog::tr("Could go");
    switch (s.area) {
    case pc::Area::Texts: return {ProjectCheckDialog::tr("Texts, notes, and mind maps"), stays, ProjectCheckDialog::tr("The documents of the binder. They always stay.")};
    case pc::Area::Trash: return {ProjectCheckDialog::tr("Documents in the Trash"), stays, ProjectCheckDialog::tr("They stay until you empty the Trash.")};
    case pc::Area::Unlisted: return {ProjectCheckDialog::tr("Texts that the binder does not list"), ProjectCheckDialog::tr("Look at them"), ProjectCheckDialog::tr("The files are there, but no document of the binder belongs to them. They would come back as documents, in the folder \"Recovered Documents\".")};
    case pc::Area::Media: return {ProjectCheckDialog::tr("Research files"), stays, ProjectCheckDialog::tr("Pictures, PDFs, recordings, and other files that you imported.")};
    case pc::Area::Pictures: return {ProjectCheckDialog::tr("Pictures in texts"), stays, ProjectCheckDialog::tr("A text, a card, an object, or a snapshot uses them.")};
    case pc::Area::PicturesUnused: return {ProjectCheckDialog::tr("Pictures that nothing uses"), goes, ProjectCheckDialog::tr("They were in a text once. No text, card, object, or snapshot names them any more.")};
    case pc::Area::Snapshots:
        return {ProjectCheckDialog::tr("Snapshots"), 10 * r.thinBytes > r.bytes ? ProjectCheckDialog::tr("Ask: %1 could go").arg(amount(r.thinBytes)) : stays,
                r.thinSnapshots > 0 ? ProjectCheckDialog::tr("When only the newest three of each document and those with a title of your own stay, %1 of them could go (%2).").arg(r.thinSnapshots).arg(amount(r.thinBytes))
                                    : ProjectCheckDialog::tr("No document has so many that some could go.")};
    case pc::Area::Objects: return {ProjectCheckDialog::tr("Objects"), stays, ProjectCheckDialog::tr("Characters, locations, and the other objects.")};
    case pc::Area::ObjectsEmpty: return {ProjectCheckDialog::tr("Objects with nothing in them"), ProjectCheckDialog::tr("Ask"), ProjectCheckDialog::tr("Objects without a name and without any text.")};
    case pc::Area::Fonts: return {ProjectCheckDialog::tr("Fonts"), stays, ProjectCheckDialog::tr("They travel with the project, so that every device shows the same text.")};
    case pc::Area::FontsUnused: return {ProjectCheckDialog::tr("Fonts that no text uses"), goes, ProjectCheckDialog::tr("No text, style, or setting of the project names them any more.")};
    case pc::Area::KeptAside: return {ProjectCheckDialog::tr("Other versions that were kept aside"), goes, ProjectCheckDialog::tr("When a file was changed elsewhere, Quillbinder kept the other version before it saved its own. Everything in them that the project does not have is in the list of old passages.")};
    case pc::Area::KeptFiles: return {ProjectCheckDialog::tr("Pictures and other files that were kept aside"), stays, ProjectCheckDialog::tr("They are old copies, too, and the project has these files nowhere else. That is why they stay. For example:") + QLatin1Char(' ') + s.list.mid(0, 5).join(QStringLiteral(", "))};
    case pc::Area::SyncCopies: return {ProjectCheckDialog::tr("Copies made by a sync program"), goes, ProjectCheckDialog::tr("OneDrive, Dropbox, and others put such copies beside a file that was changed on two devices. Quillbinder does not use them. They were compared, too.")};
    case pc::Area::SpareCopies: return {ProjectCheckDialog::tr("Spare copies of the project file"), stays, ProjectCheckDialog::tr("The last three, in case the project file is damaged.")};
    case pc::Area::Leftovers: return {ProjectCheckDialog::tr("Leftovers of interrupted work"), goes, ProjectCheckDialog::tr("Damaged project files that were put aside, and files of a save that was cut off.")};
    case pc::Area::Layouts: return {ProjectCheckDialog::tr("Window layouts"), stays, ProjectCheckDialog::tr("How the window looked, one small file for each computer.")};
    case pc::Area::LayoutsOld: return {ProjectCheckDialog::tr("Window layouts not used for a year"), goes, ProjectCheckDialog::tr("Of computers that have not opened the project for a year.")};
    case pc::Area::LiveSyncKept: return {ProjectCheckDialog::tr("Texts that Live Sync kept"), goes, ProjectCheckDialog::tr("Live Sync keeps a text before another device takes a document over. They were compared, too.")};
    case pc::Area::LiveSync: return {ProjectCheckDialog::tr("The state of Live Sync"), stays, ProjectCheckDialog::tr("What the devices agreed on, and what is still on its way. It is never touched.")};
    case pc::Area::Questions: return {ProjectCheckDialog::tr("Questions about texts changed on two devices"), ProjectCheckDialog::tr("Answer them"), ProjectCheckDialog::tr("They wait for your answer.")};
    case pc::Area::Collection: return {ProjectCheckDialog::tr("The collection \"Old Passages\""), stays, ProjectCheckDialog::tr("Every sentence that stood only in an old copy, kept by a cleanup.")};
    case pc::Area::Project: return {ProjectCheckDialog::tr("Project file, settings, and keys"), stays, ProjectCheckDialog::tr("Quillbinder needs them.")};
    case pc::Area::Unknown:
    case pc::Area::Count: break;
    }
    return {ProjectCheckDialog::tr("Files that are not Quillbinder's"), stays, ProjectCheckDialog::tr("Something else put them into the project's folder. They stay. For example:") + QLatin1Char(' ') + s.list.mid(0, 5).join(QStringLiteral(", "))};
}

namespace {

QString kindOf(const pc::Finding &f)
{
    switch (f.what) {
    case pc::What::Text: return ProjectCheckDialog::tr("Text");
    case pc::What::Notes: return ProjectCheckDialog::tr("Notes");
    case pc::What::Comment: return ProjectCheckDialog::tr("Comments and footnotes");
    case pc::What::Title: return ProjectCheckDialog::tr("Title");
    case pc::What::Synopsis: return ProjectCheckDialog::tr("Synopsis");
    case pc::What::Object: return ProjectCheckDialog::tr("Object");
    case pc::What::MindMap: return ProjectCheckDialog::tr("Mind map");
    case pc::What::Names: return ProjectCheckDialog::tr("Labels, keywords, and names");
    case pc::What::Other: break;
    }
    return ProjectCheckDialog::tr("Data of a writing tool");
}

QString placeOf(const pc::Finding &f)
{
    if (f.kept.isValid())
        return ProjectCheckDialog::tr("The project's collection");
    switch (f.from) {
    case pc::From::Snapshot: return ProjectCheckDialog::tr("Snapshot");
    case pc::From::KeptAside: return ProjectCheckDialog::tr("Kept aside");
    case pc::From::SyncCopy: return ProjectCheckDialog::tr("Copy made by a sync program");
    case pc::From::SpareCopy: return ProjectCheckDialog::tr("Spare copy");
    case pc::From::LiveSync: return ProjectCheckDialog::tr("Kept by Live Sync");
    case pc::From::ProjectCopy: return ProjectCheckDialog::tr("Other copy: %1").arg(QFileInfo(f.copy).fileName());
    case pc::From::Backup: break;
    }
    return ProjectCheckDialog::tr("Backup: %1").arg(QFileInfo(f.copy).fileName());
}

} // namespace

QString checkparts::stateOf(const pc::Copy &c)
{
    switch (c.state) {
    case pc::Copy::Compared: return c.rule == pc::Copy::Stays ? ProjectCheckDialog::tr("Stays") : ProjectCheckDialog::tr("Could go");
    case pc::Copy::NoKey: return c.otherId ? ProjectCheckDialog::tr("Not opened, perhaps of another project") : ProjectCheckDialog::tr("Not opened: its key is not here");
    case pc::Copy::Damaged: return c.texts > 0 ? ProjectCheckDialog::tr("Partly damaged, stays") : ProjectCheckDialog::tr("Not opened: damaged");
    case pc::Copy::TooLarge: return ProjectCheckDialog::tr("Not opened: too large");
    case pc::Copy::Other: return ProjectCheckDialog::tr("Of another project, not compared");
    case pc::Copy::NoProject: break;
    }
    return ProjectCheckDialog::tr("No Quillbinder project in it");
}

void ProjectCheckDialog::showResult()
{
    showOverview();
    showPassages();
    showCopies();
    showProblems();
    m_tabs->setCurrentIndex(0);
}

void ProjectCheckDialog::showOverview()
{
    const pc::Result &r = m_result;
    int compared = 0;
    qint64 bytes = 0;
    for (const pc::Copy &c : r.copies)
        if (!c.aside && (c.state == pc::Copy::Compared || c.texts > 0)) {
            ++compared;
            bytes += c.bytes;
        }
    QStringList l;
    l << (r.freeInProject() > 0 ? tr("The project takes %1. %2 of it could go.").arg(amount(r.bytes), amount(r.freeInProject()))
                                : tr("The project takes %1. Nothing in it could go.").arg(amount(r.bytes)));
    l << (compared > 0 ? tr("Its backups and other copies: %1, together %2. %3 of it could go.").arg(compared).arg(amount(bytes), amount(r.freeInBackups()))
                       : tr("No backup or other copy of this project was found and opened."));
    int fresh = 0, words = 0;
    for (const pc::Finding &f : r.findings)
        if (f.newWords > 0) {
            ++fresh;
            words += f.newWords;
        }
    l << (r.findings.isEmpty() ? tr("Every sentence of the old copies is still in the project.")
          : fresh > 0          ? tr("Old texts with sentences that the project does not have any more: %1, together about %2 words. They are under \"Old Passages\".").arg(fresh).arg(QLocale().toString(words))
                               : tr("Only earlier wordings of sentences that are still there were found. They are under \"Old Passages\"."));
    if (!r.kept.isEmpty()) {
        int n = 0;
        for (const pc::Finding &f : r.kept)
            n += f.words;
        l << tr("Passages that a cleanup has kept in the project's collection: %1, together %2 words.").arg(QLocale().toString(r.kept.size()), QLocale().toString(n));
    }
    l << (r.problems.isEmpty() ? tr("Every file of the project can be read.") : tr("Something is not in order: %1. Look under \"Files\".").arg(r.problems.size()));
    if (r.syncFolder)
        l << tr("The project lies in the folder of a sync program.");
    if (const int n = cleanup::cameBack(cleanup::asidesOf(m_project->folderPath(), m_projectId, {m_backupFolder}), m_project->folderPath()); n > 0) // 0.115.0
        l << tr("Files of an earlier cleanup that are in their old places again: %1. A sync program can bring them back. No text is lost by it, and Clean Up... takes them away once more.").arg(n);
    m_head->setText(l.join(QLatin1Char('\n')));
    m_areas->clear();
    for (const pc::AreaSum &s : r.areas) {
        const AreaText t = textOf(s, r);
        auto *i = new QTreeWidgetItem(m_areas, {t.name, QLocale().toString(s.things > 0 ? s.things : s.files), amount(s.bytes), t.suggestion});
        i->setData(0, Qt::ToolTipRole, t.what);
        i->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        i->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
    }
    fit(m_areas, 420);
    if (m_areas->topLevelItemCount() > 0)
        m_areas->setCurrentItem(m_areas->topLevelItem(0));
}

void ProjectCheckDialog::showPassages()
{
    const QString wanted = m_search->text().simplified();
    m_findings->clear();
    int shown = 0, hidden = 0, words = 0;
    const int found_ = int(m_result.findings.size());
    for (int n = 0; n < found_ + m_result.kept.size(); ++n) {
        const pc::Finding &f = n < found_ ? m_result.findings.at(n) : m_result.kept.at(n - found_);
        const bool found = wanted.isEmpty() || f.title.contains(wanted, Qt::CaseInsensitive)
            || std::any_of(f.passages.begin(), f.passages.end(), [&](const pc::Passage &p) { return p.text.simplified().contains(wanted, Qt::CaseInsensitive); });
        if ((m_onlyNew->isChecked() && f.newWords == 0) || (!m_snapshotsToo->isChecked() && f.inSnapshot) || (!m_keptToo->isChecked() && f.kept.isValid()) || !found) {
            ++hidden;
            continue;
        }
        ++shown;
        const int w = m_onlyNew->isChecked() ? f.newWords : f.words;
        words += w;
        const QString title = f.title.trimmed().isEmpty() ? (f.id == QLatin1String("PROJECT") ? tr("Project notes") : tr("(without a title)")) : f.title;
        auto *i = new QTreeWidgetItem(m_findings, {f.what == pc::What::Text ? title : tr("%1 (%2)").arg(title, kindOf(f)), day(f.when), QLocale().toString(w), placeOf(f)});
        i->setData(0, kRow, n);
        i->setToolTip(3, f.kept.isValid() ? i->text(3) : QDir::toNativeSeparators(f.copy));
        i->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        if (f.documentGone)
            i->setText(0, i->text(0) + QLatin1Char(' ') + tr("[deleted]"));
        else if (f.inTrash)
            i->setText(0, i->text(0) + QLatin1Char(' ') + tr("[Trash]"));
    }
    fit(m_findings, 340);
    m_keptToo->setVisible(!m_result.kept.isEmpty());
    m_passageHead->setText(tr("These sentences stand in an old copy and nowhere in the project any more, neither in another document nor in the Trash. Shown: %1, with %2 words. Not shown: %3.")
                               .arg(shown).arg(QLocale().toString(words)).arg(hidden));
    m_tabs->setTabText(1, tr("Old Passages (%1)").arg(shown));
    if (shown > 0)
        m_findings->setCurrentItem(m_findings->topLevelItem(0));
    showPassage();
}

const pc::Finding *ProjectCheckDialog::passage() const
{
    const QTreeWidgetItem *i = m_findings->currentItem();
    const int n = i ? i->data(0, kRow).toInt() : -1, found = int(m_result.findings.size());
    if (n < 0 || n >= found + m_result.kept.size())
        return nullptr;
    return n < found ? &m_result.findings.at(n) : &m_result.kept.at(n - found);
}

void ProjectCheckDialog::showPassage()
{
    const pc::Finding *chosen = passage();
    m_text->clear();
    m_goTo->setEnabled(chosen && m_project->item(chosen->id));
    m_toNew->setEnabled(chosen);
    m_drop->setEnabled(chosen && chosen->kept.isValid());
    m_drop->setVisible(!m_result.kept.isEmpty());
    if (!chosen)
        return;
    const pc::Finding &f = *chosen;
    const QString wanted = m_search->text().simplified();
    QString html;
    QStringList about;
    about << kindOf(f);
    if (f.documentGone)
        about << tr("the document is not in the project any more");
    if (f.inSnapshot)
        about << tr("a snapshot of the project still has all of it");
    if (f.kept.isValid())
        about << tr("in the project's collection since %1").arg(day(f.kept));
    html += QStringLiteral("<p><i>") + about.join(QStringLiteral("; ")).toHtmlEscaped() + QStringLiteral("</i></p>");
    for (const pc::Passage &p : f.passages) {
        if (m_onlyNew->isChecked() && p.similar)
            continue;
        QString t = p.text.toHtmlEscaped().replace(QLatin1Char('\n'), QLatin1String("<br>"));
        if (!wanted.isEmpty())
            t.replace(QRegularExpression(QLatin1Char('(') + QRegularExpression::escape(wanted.toHtmlEscaped()) + QLatin1Char(')'), QRegularExpression::CaseInsensitiveOption), QStringLiteral("<b>\\1</b>"));
        html += QStringLiteral("<p>") + t + QStringLiteral("</p>");
        if (p.similar)
            html += QStringLiteral("<p><small>") + tr("(Something like it is in the project.)").toHtmlEscaped() + QStringLiteral("</small></p>");
        html += QStringLiteral("<hr>");
    }
    m_text->setHtml(html);
}

void ProjectCheckDialog::showCopies()
{
    const pc::Result &r = m_result;
    m_copies->clear();
    int others = 0, closed = 0, could = 0;
    for (const pc::Copy &c : r.copies) {
        if (c.aside) // (after a cleanup: it is under "Earlier Cleanups")
            continue;
        if (c.state == pc::Copy::Other) {
            ++others;
            continue;
        }
        closed += c.state == pc::Copy::Compared || c.texts > 0 ? 0 : 1;
        could += c.rule == pc::Copy::CouldGo ? 1 : 0;
        const bool opened = c.state == pc::Copy::Compared || c.texts > 0;
        auto *i = new QTreeWidgetItem(m_copies, {day(c.when), amount(c.bytes), c.fontBytes > 0 ? amount(c.fontBytes) : QString(), opened ? QLocale().toString(c.differing) : QString(), stateOf(c), QFileInfo(c.path).fileName()});
        QStringList tip{QDir::toNativeSeparators(c.path)};
        if (!c.reason.isEmpty())
            tip << c.reason;
        if (!c.backup)
            tip << tr("A folder with the whole project. Only you know whether you still need it.");
        if (c.synced)
            tip << tr("A copy that a sync program made of a backup");
        if (c.ofOld)
            tip << tr("Its name is not one that the clean-up of the backups knows (an earlier title, or from before the project was encrypted), so nothing ever clears it away.");
        if (c.backup && !c.encrypted && crypto::backupsEncrypted(m_project))
            tip << tr("It is not encrypted: anybody who has the file can read it.");
        i->setData(0, kRow, int(&c - r.copies.constData()));
        for (int k = 0; k < m_copies->columnCount(); ++k)
            i->setToolTip(k, tip.join(QLatin1Char('\n')));
        for (int k : {1, 2, 3})
            i->setTextAlignment(k, Qt::AlignRight | Qt::AlignVCenter);
    }
    fit(m_copies, 300);
    m_copies->setCurrentItem(m_copies->topLevelItem(0));
    QStringList l;
    l << tr("Suggested to stay in each folder: the newest ten backups, the last one of each day for 30 days, of each month for a year, and of each year for good. The others (%1) could go, but only after their old passages are kept in the project.").arg(could);
    if (closed > 0)
        l << tr("Not opened: %1. They stay as they are.").arg(closed);
    if (others > 0)
        l << tr("Backups of other projects, not compared: %1.").arg(others);
    if (r.backupFontFolders > 0)
        l << tr("The fonts beside the backups take %1.").arg(amount(r.backupFontFolders));
    if (!r.lostFiles.isEmpty()) {
        qint64 bytes = 0;
        for (const pc::LostFile &f : r.lostFiles)
            bytes += f.bytes;
        l << tr("Pictures and other files that only an old copy has: %1, together %2.").arg(r.lostFiles.size()).arg(amount(bytes));
    }
    m_copiesHead->setText(l.join(QLatin1Char('\n')));
    m_tabs->setTabText(2, tr("Backups and Copies (%1)").arg(m_copies->topLevelItemCount()));
    m_more->setEnabled(closedCopy() != nullptr);
}

void ProjectCheckDialog::showProblems()
{
    m_problems->clear();
    for (const pc::Problem &p : std::as_const(m_result.problems)) {
        QString what;
        switch (p.kind) {
        case pc::Problem::Unreadable: what = tr("Cannot be read"); break;
        case pc::Problem::TextMissing: what = tr("The text is missing"); break;
        case pc::Problem::Unlisted: what = tr("Not in the binder"); break;
        case pc::Problem::PictureMissing: what = tr("The picture is missing"); break;
        case pc::Problem::Unfinished: what = tr("A save was cut off"); break;
        }
        auto *i = new QTreeWidgetItem(m_problems, {what, p.title, QDir::toNativeSeparators(p.file), p.reason});
        i->setToolTip(2, i->text(2));
        i->setToolTip(3, p.reason);
    }
    fit(m_problems, 300);
    m_problemsHead->setText(m_result.problems.isEmpty() ? tr("Every file of the project can be read. Files: %1, documents: %2, words in the texts: %3, snapshots: %4.")
                                                              .arg(QLocale().toString(m_result.files), QLocale().toString(m_result.documents), QLocale().toString(m_result.words), QLocale().toString(m_result.snapshots))
                                                        : tr("These files need a look. A snapshot or a backup may have the file in good order."));
    m_tabs->setTabText(3, m_result.problems.isEmpty() ? tr("Files") : tr("Files (%1)").arg(m_result.problems.size()));
}

// ---- backups that this device has no key for

// (the chosen one; else the newest that is surely the project's; else the newest)
const pc::Copy *ProjectCheckDialog::closedCopy() const
{
    if (const QTreeWidgetItem *i = m_copies->currentItem())
        if (const int row = i->data(0, kRow).toInt(); row < m_result.copies.size() && m_result.copies.at(row).state == pc::Copy::NoKey)
            return &m_result.copies.at(row);
    const pc::Copy *found = nullptr;
    for (const pc::Copy &c : m_result.copies)
        if (c.state == pc::Copy::NoKey) {
            if (!c.otherId)
                return &c;
            if (!found)
                found = &c;
        }
    return found;
}

bool ProjectCheckDialog::openMore(const QString &words, QString *why)
{
    const pc::Copy *c = closedCopy();
    const QList<decryptcopy::Source> l = c ? decryptcopy::find(c->path, why) : QList<decryptcopy::Source>();
    if (l.isEmpty())
        return false;
    auto ring = std::make_shared<crypto::KeyRing>();
    if (!decryptcopy::openWithWords(*ring, l.first(), words, why))
        return false;
    m_rings << ring;
    return true;
}

bool ProjectCheckDialog::openMore(const QString &keyFile, const QString &passphrase, QString *why)
{
    const pc::Copy *c = closedCopy();
    const QList<decryptcopy::Source> l = c ? decryptcopy::find(c->path, why) : QList<decryptcopy::Source>();
    if (l.isEmpty())
        return false;
    auto ring = std::make_shared<crypto::KeyRing>();
    if (!decryptcopy::openWithKeyFile(*ring, l.first(), keyFile, passphrase, why))
        return false;
    m_rings << ring;
    return true;
}

void ProjectCheckDialog::askForMore()
{
    const pc::Copy *c = closedCopy();
    if (!c)
        return;
    QString why;
    const QList<decryptcopy::Source> l = decryptcopy::find(c->path, &why);
    if (l.isEmpty()) {
        QMessageBox::information(this, windowTitle(), why);
        return;
    }
    const decryptcopy::Source &s = l.first();
    const QString name = QFileInfo(c->path).fileName();
    bool ok = false, opened = false;
    if (s.words) {
        QInputDialog ask(this);
        ask.setObjectName(QStringLiteral("checkWords"));
        ask.setProperty("qbSecret", true); // (Android: the words are in no picture of the screen, mobile::keepOutOfPictures)
        ask.setWindowTitle(tr("Open More Backups"));
        ask.setLabelText(s.sheet.isEmpty() ? tr("The six words of the recovery sheet for this backup:\n%1").arg(name) : tr("The six words of sheet %1, for this backup:\n%2").arg(s.sheet, name));
        // (the keyboard on the screen keeps no word of them; set at the window, which gives its field its own hints when it is shown)
        ask.setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText);
        ok = ask.exec() == QDialog::Accepted;
        const QString words = ask.textValue();
        if (!ok)
            return;
        opened = openMore(words, &why);
    } else {
        QMessageBox::information(this, tr("Open More Backups"), tr("This backup was encrypted before version 0.113:\n%1\n\nThe file with the secret key opens it. It is called \"my-key-secret.asc\" and lies in your folder \"Quillbinder Keys\". Choose it next, then type its passphrase.").arg(name));
        const QString file = QFileDialog::getOpenFileName(this, tr("Choose the Key File"), decryptcopy::keysBeside(s), tr("Key files (*.asc *.gpg *.pgp *.key)"));
        if (file.isEmpty())
            return;
        const QString pass = QInputDialog::getText(this, tr("Open More Backups"), tr("The passphrase of this key:"), QLineEdit::Password, QString(), &ok);
        if (!ok)
            return;
        opened = openMore(file, pass, &why);
    }
    if (!opened) {
        QMessageBox::warning(this, tr("Open More Backups"), why);
        return;
    }
    if (run())
        m_tabs->setCurrentIndex(2);
}

// ---------------------------------------------------------------------------------------------------------------------

QString ProjectCheckDialog::numbers() const
{
    // (in English whatever language the window has: they are read by those who work on Quillbinder)
    static const char *const areas[] = {"texts", "trash", "unlisted", "research", "pictures", "pictures unused", "snapshots", "objects", "objects empty", "fonts", "fonts unused", "kept aside", "files only there", "sync copies",
                                        "spare copies", "leftovers", "layouts", "layouts old", "live sync kept", "live sync", "questions", "old passages", "project", "unknown"};
    static const char *const states[] = {"compared", "no key", "damaged", "too large", "other project", "no project"};
    static const char *const kinds[] = {"text", "notes", "comments", "titles", "synopses", "objects", "mind maps", "names", "tool data"};
    static const char *const problems[] = {"unreadable", "text missing", "not in the binder", "picture missing", "save cut off"};
    const pc::Result &r = m_result;
    QStringList l;
    l << QStringLiteral("Check and Clean Up, Quillbinder %1, %2").arg(QStringLiteral(QB_APP_VERSION), day(QDateTime::currentDateTime()));
    l << QStringLiteral("Project: %1 files, %2 bytes, %3 documents, %4 words, %5 snapshots, encrypted %6, in a sync folder %7, read in %8 s")
             .arg(r.files).arg(r.bytes).arg(r.documents).arg(r.words).arg(r.snapshots).arg(m_project->isEncrypted() ? 1 : 0).arg(r.syncFolder ? 1 : 0).arg(r.seconds);
    l << QStringLiteral("Could go: %1 bytes of the project, %2 bytes of the backups, %3 snapshots with %4 bytes").arg(r.freeInProject()).arg(r.freeInBackups()).arg(r.thinSnapshots).arg(r.thinBytes);
    l << QString() << QStringLiteral("Project's folder: area, files, things, bytes");
    for (const pc::AreaSum &s : r.areas)
        l << QStringLiteral("  %1, %2, %3, %4").arg(QLatin1String(areas[int(s.area)])).arg(s.files).arg(s.things).arg(s.bytes);
    l << QString() << QStringLiteral("Copies: folder, date, bytes, of it fonts, texts, other sentences, state, suggestion, encrypted, notes");
    QStringList folders;
    for (const pc::Copy &c : r.copies) {
        if (!folders.contains(c.folder))
            folders << c.folder;
        QStringList notes;
        if (!c.backup)
            notes << QStringLiteral("folder");
        if (c.ofOld)
            notes << QStringLiteral("old name");
        if (c.synced)
            notes << QStringLiteral("sync copy");
        if (c.otherDevice)
            notes << QStringLiteral("other device");
        if (c.incomplete)
            notes << QStringLiteral("incomplete");
        if (c.otherId)
            notes << QStringLiteral("other id");
        l << QStringLiteral("  %1, ").arg(folders.indexOf(c.folder) + 1) + QStringLiteral("%1, %2, %3, %4, %5, %6, %7, %8, %9").arg(day(c.when)).arg(c.bytes).arg(c.fontBytes).arg(c.texts).arg(c.differing).arg(QLatin1String(states[int(c.state)]))
                 .arg(c.rule == pc::Copy::Stays ? QStringLiteral("stays") : c.rule == pc::Copy::CouldGo ? QStringLiteral("could go") : QStringLiteral("stays unread")).arg(c.encrypted ? 1 : 0).arg(notes.join(QLatin1Char('+')));
    }
    l << QStringLiteral("Fonts beside the backups: %1 bytes").arg(r.backupFontFolders);
    int count[9] = {}, words[9] = {}, fresh[9] = {}, inSnapshots = 0, gone = 0;
    for (const pc::Finding &f : r.findings) {
        ++count[int(f.what)];
        words[int(f.what)] += f.words;
        fresh[int(f.what)] += f.newWords;
        inSnapshots += f.inSnapshot ? 1 : 0;
        gone += f.documentGone ? 1 : 0;
    }
    l << QString() << QStringLiteral("Old passages: kind, texts, words, words without anything like them");
    for (int i = 0; i < 9; ++i)
        if (count[i] > 0)
            l << QStringLiteral("  %1, %2, %3, %4").arg(QLatin1String(kinds[i])).arg(count[i]).arg(words[i]).arg(fresh[i]);
    l << QStringLiteral("  a snapshot has all of it: %1, document deleted: %2").arg(inSnapshots).arg(gone);
    qint64 lost = 0;
    for (const pc::LostFile &f : r.lostFiles)
        lost += f.bytes;
    l << QStringLiteral("Files only in old copies: %1, %2 bytes").arg(r.lostFiles.size()).arg(lost);
    int wrong[5] = {};
    for (const pc::Problem &p : r.problems)
        ++wrong[int(p.kind)];
    l << QString() << QStringLiteral("Problems: %1").arg(r.problems.size());
    for (int i = 0; i < 5; ++i)
        if (wrong[i] > 0)
            l << QStringLiteral("  %1: %2").arg(QLatin1String(problems[i])).arg(wrong[i]);
    return l.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

bool ProjectCheckDialog::saveNumbers(const QString &file, QString *why) const
{
    QSaveFile f(file);
    if (f.open(QIODevice::WriteOnly) && f.write(numbers().toUtf8()) >= 0 && f.commit())
        return true;
    *why = f.errorString();
    return false;
}

} // namespace qb
