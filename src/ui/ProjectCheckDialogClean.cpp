// Project > Check and Clean Up..., the pages after the look (0.114.0): what goes, the work, and the cleanups that were made (core/ProjectCleanup.h).
#include "ui/ProjectCheckDialog.h"
#include "ui/ProjectCheckParts.h"

#include "core/Backup.h"
#include "core/OldPassages.h"
#include "core/Project.h"
#include "core/crypto/Vault.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMessageBox>
#include <QMutex>
#include <QProgressBar>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabWidget>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <atomic>

namespace qb {

namespace pc = projectcheck;
using namespace checkparts;

namespace {

constexpr int kArea = Qt::UserRole + 2;
QString shown(const QString &path) { return QDir::toNativeSeparators(path); }
QString number(qint64 n) { return QLocale().toString(n); }
QString staysAside(int files)
{
    return ProjectCheckDialog::tr("The project is shared now. Files that belong to all devices (snapshots, pictures, and the like) stay aside for as long as it is: %1.").arg(number(files));
}

} // namespace

// How far the work is: told by its thread, shown by the window's
struct ProjectCheckDialog::Work {
    QMutex lock;
    cleanup::Stage stage = cleanup::Stage::Backup;
    int done = 0, total = 0;
    QString what;
    std::atomic<bool> stop{false};
};

// ---------------------------------------------------------------------------------------------------------------------

void ProjectCheckDialog::makePages()
{
    // ---- what goes
    auto *choose = new QWidget(m_pages);
    auto *v = new QVBoxLayout(choose);
    v->setContentsMargins(0, 0, 0, 0);
    m_choiceHead = text(QString(), choose, "cleanHead");
    v->addWidget(m_choiceHead);
    m_areaPart = new QWidget(choose);
    m_areaBoxes = new QVBoxLayout(m_areaPart);
    m_areaBoxes->setContentsMargins(0, 0, 0, 0);
    v->addWidget(m_areaPart);
    m_snapshotChoice = new QComboBox(choose);
    m_snapshotChoice->setObjectName(QStringLiteral("cleanSnapshots"));
    m_snapshotChoice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    v->addWidget(m_snapshotChoice);
    m_backupChoice = table(choose, "cleanBackups", {tr("With a tick: it goes"), tr("Size"), tr("Suggestion"), tr("Name")});
    m_backupChoice->setRootIsDecorated(true);
    v->addWidget(m_backupChoice, 1);
    auto *h = new QHBoxLayout;
    m_asSuggested = button(tr("&As Suggested"), choose, "cleanSuggested");
    m_newestThree = button(tr("Only the &Newest Three of This Folder Stay"), choose, "cleanNewestThree");
    m_newestThree->setToolTip(tr("For a device whose project also lies on your NAS or another device. It takes the folder of the chosen row."));
    h->addWidget(m_asSuggested);
    h->addWidget(m_newestThree);
    h->addStretch(1);
    v->addLayout(h);
    m_sum = text(QString(), choose, "cleanSum");
    QFont bold = m_sum->font();
    bold.setBold(true);
    m_sum->setFont(bold);
    v->addWidget(m_sum);
    m_choiceNot = text(QString(), choose, "cleanNot");
    m_choiceNot->setStyleSheet(QStringLiteral("color: #c0392b;"));
    v->addWidget(m_choiceNot);
    m_pages->addWidget(choose);

    // ---- while it runs
    auto *busy = new QWidget(m_pages);
    auto *w = new QVBoxLayout(busy);
    w->setContentsMargins(0, 0, 0, 0);
    m_workHead = text(QString(), busy, "cleanWorkHead");
    m_workHead->setFont(bold);
    w->addWidget(m_workHead);
    w->addWidget(text(tr("Please leave the program open. Stop brings everything back to where it was."), busy, "cleanWorkText"));
    w->addSpacing(8);
    m_workDoing = text(QString(), busy, "cleanDoing");
    m_workDoing->setTextInteractionFlags(Qt::NoTextInteraction);
    m_workDoing->setMinimumHeight(2 * fontMetrics().lineSpacing());
    m_workDoing->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    w->addWidget(m_workDoing);
    m_workBar = new QProgressBar(busy);
    m_workBar->setObjectName(QStringLiteral("cleanProgress"));
    w->addWidget(m_workBar);
    w->addStretch(1);
    m_pages->addWidget(busy);

    // ---- the cleanups that were made
    auto *made = new QWidget(m_pages);
    auto *mv = new QVBoxLayout(made);
    mv->setContentsMargins(0, 0, 0, 0);
    m_report = text(QString(), made, "cleanReport");
    mv->addWidget(m_report);
    m_cleanupList = table(made, "cleanList", {tr("Cleanup of"), tr("Files"), tr("Size"), tr("Kept until"), tr("State"), tr("Where")});
    mv->addWidget(m_cleanupList, 1);
    m_cleanupWhat = text(QString(), made, "cleanWhat");
    m_cleanupWhat->setMinimumHeight(4 * fontMetrics().lineSpacing());
    m_cleanupWhat->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    mv->addWidget(m_cleanupWhat);
    auto *mh = new QHBoxLayout;
    m_undo = button(tr("&Undo the Cleanup..."), made, "cleanUndo");
    m_delete = button(tr("&Delete for Good..."), made, "cleanDelete");
    m_showFolder = button(tr("Show the &Folder"), made, "cleanFolder");
    mh->addWidget(m_undo);
    mh->addWidget(m_delete);
    mh->addWidget(m_showFolder);
    mh->addStretch(1);
    mv->addLayout(mh);
    m_pages->addWidget(made);

    connect(m_backupChoice, &QTreeWidget::itemChanged, this, [this] { showSum(); });
    // (Android: a tick is smaller than a fingertip, so a tap on the date beside it does the same. A tap on the tick itself has changed it already)
    connect(m_backupChoice, &QTreeWidget::itemPressed, m_backupChoice, [this](QTreeWidgetItem *i) { m_backupChoice->setProperty("tickBefore", i->data(0, Qt::CheckStateRole)); });
    connect(m_backupChoice, &QTreeWidget::itemClicked, m_backupChoice, [this](QTreeWidgetItem *i, int column) {
        const QVariant was = m_backupChoice->property("tickBefore"), is = i->data(0, Qt::CheckStateRole);
        if (column == 0 && was.isValid() && was == is) {
            i->setCheckState(0, i->checkState(0) == Qt::Checked ? Qt::Unchecked : Qt::Checked);
            m_backupChoice->setProperty("tickBefore", i->data(0, Qt::CheckStateRole));
        }
    });
    connect(m_snapshotChoice, &QComboBox::currentIndexChanged, this, [this] { showSum(); });
    connect(m_asSuggested, &QPushButton::clicked, this, [this] { suggest(0); });
    connect(m_newestThree, &QPushButton::clicked, this, [this] { suggest(3); });
    connect(m_cleanupList, &QTreeWidget::currentItemChanged, this, [this] {
        const cleanup::Aside *a = chosenCleanup();
        const bool other = a && a->device != backup::deviceCode();
        const bool busyThere = other && a->state == cleanup::Aside::Moving;
        const int waiting = a ? cleanup::waitsForSharing(m_project, a->place) : 0;
        int files = 0;
        for (const QString &p : a ? cleanup::placesOf(a->place) : QStringList())
            files += int(cleanup::readPlace(p).files.size());
        m_undo->setEnabled(a && !busyThere && (waiting == 0 || waiting < files));
        m_delete->setEnabled(a && a->state != cleanup::Aside::Moving);
        m_showFolder->setEnabled(a);
        QStringList l;
        if (a) {
            int snapshots = 0, own = 0, backups = 0;
            for (const cleanup::Aside::File &f : a->files)
                ++(f.snapshot ? snapshots : f.project ? own : backups);
            l << tr("Backups: %1, snapshots: %2, other files of the project: %3.").arg(number(backups), number(snapshots), number(own));
            for (const QString &p : a->others)
                l << tr("Also in: %1").arg(shown(p));
            if (busyThere)
                l << tr("Another device is making it now, or was cut off. It can bring the files back when it opens the project.");
            else if (other)
                l << tr("Another device made it.");
            if (waiting > 0)
                l << staysAside(waiting);
            if (a->state == cleanup::Aside::Moving && !other)
                l << tr("It was cut off. Undo the Cleanup... brings the files back.");
            if (a->state == cleanup::Aside::Deleting)
                l << tr("The deleting was cut off. What is still there can be brought back or deleted.");
        }
        m_cleanupWhat->setText(l.join(QLatin1Char('\n')));
    });
    connect(m_undo, &QPushButton::clicked, this, &ProjectCheckDialog::askAndUndo);
    connect(m_delete, &QPushButton::clicked, this, &ProjectCheckDialog::askAndDelete);
    connect(m_showFolder, &QPushButton::clicked, this, [this] {
        if (const cleanup::Aside *a = chosenCleanup())
            QDesktopServices::openUrl(QUrl::fromLocalFile(a->place));
    });
}

// ---------------------------------------------------------------------------------------------------------------------
// what goes

void ProjectCheckDialog::showChoices()
{
    const pc::Result &r = m_result;
    cleanup::Wanted w = cleanup::suggested(m_project, r, &m_only);
    const bool all = cleanup::snapshotsMayGo(m_project);
    m_choiceHead->setText(all ? tr("This is a suggestion. What has a tick goes into a folder beside the backups, and you can bring it back for 30 days.")
                          : m_project->scrivenerPath.isEmpty()
                              ? tr("This is a suggestion. What has a tick goes into a folder beside the backups, and you can bring it back for 30 days. The project is shared: its texts, pictures, and snapshots belong to all devices and stay.")
                              : tr("This is a suggestion. What has a tick goes into a folder beside the backups, and you can bring it back for 30 days. The project is in Scrivener's format: its pictures and snapshots stay."));
    // the areas
    qDeleteAll(m_areaPart->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly));
    while (QLayoutItem *i = m_areaBoxes->takeAt(0))
        delete i;
    m_boxes.clear();
    const QSet<pc::Area> may = cleanup::areasThatMayGo(m_project);
    for (const pc::AreaSum &s : r.areas) {
        if (!may.contains(s.area) || !pc::couldGo(s.area))
            continue;
        const AreaText t = textOf(s, r);
        auto *row = new QWidget(m_areaPart);
        auto *rh = new QHBoxLayout(row);
        rh->setContentsMargins(0, 0, 0, 0);
        auto *b = new QCheckBox(tr("%1: %2, %3").arg(t.name, number(s.things > 0 ? s.things : s.files), amount(s.bytes)), row);
        b->setObjectName(QStringLiteral("cleanArea%1").arg(int(s.area)));
        b->setProperty("area", int(s.area));
        b->setChecked(w.areas.contains(s.area));
        b->setToolTip(t.what);
        connect(b, &QCheckBox::toggled, this, [this] { showSum(); });
        rh->addWidget(b);
        if (s.area == pc::Area::PicturesUnused) {
            auto *look = button(tr("&Show Them..."), row, "cleanShowPictures");
            connect(look, &QPushButton::clicked, this, &ProjectCheckDialog::showUnused);
            rh->addWidget(look);
        }
        rh->addStretch(1);
        m_areaBoxes->addWidget(row);
        m_boxes << b;
    }
    // the snapshots
    {
        const QSignalBlocker quiet(m_snapshotChoice);
        const pc::AreaSum *s = r.area(pc::Area::Snapshots);
        m_snapshotChoice->clear();
        m_snapshotChoice->setVisible(all && s);
        if (all && s) {
            m_snapshotChoice->addItem(tr("All snapshots stay (%1, %2)").arg(number(r.snapshots), amount(s->bytes)), int(cleanup::Wanted::All));
            if (r.thinSnapshots > 0)
                m_snapshotChoice->addItem(tr("The newest three of each document and those with a title of your own stay (%1 go, %2)").arg(number(r.thinSnapshots), amount(r.thinBytes)), int(cleanup::Wanted::Thin));
            m_snapshotChoice->addItem(tr("No snapshot stays (%1 go, %2)").arg(number(r.snapshots), amount(s->bytes)), int(cleanup::Wanted::None));
            m_snapshotChoice->setCurrentIndex(qMax(0, m_snapshotChoice->findData(int(w.snapshots))));
        }
    }
    // the backups, by their folders
    {
        const QSignalBlocker quiet(m_backupChoice);
        m_backupChoice->clear();
        QHash<QString, QTreeWidgetItem *> folders;
        for (int n = 0; n < r.copies.size(); ++n) {
            const pc::Copy &c = r.copies.at(n);
            if (!c.backup || c.aside || c.state == pc::Copy::Other)
                continue;
            QTreeWidgetItem *&f = folders[c.folder];
            if (!f) {
                f = new QTreeWidgetItem(m_backupChoice);
                f->setData(0, kRow, -1);
                f->setData(0, kArea, c.folder);
                f->setFirstColumnSpanned(true);
                f->setExpanded(true);
            }
            const bool can = c.state == pc::Copy::Compared && !c.waiting;
            const QString why = !can ? (c.waiting ? tr("Stays: it waits for the folder for backups") : stateOf(c))
                : m_only.contains(c.path) ? tr("Stays: files that no other copy has (%1)").arg(m_only.value(c.path))
                                          : stateOf(c);
            auto *i = new QTreeWidgetItem(f, {day(c.when), amount(c.bytes), why, QFileInfo(c.path).fileName()});
            i->setData(0, kRow, n);
            i->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            i->setToolTip(3, shown(c.path));
            i->setToolTip(2, c.reason.isEmpty() ? why : c.reason);
            if (can)
                i->setCheckState(0, w.backups.contains(c.path) ? Qt::Checked : Qt::Unchecked);
        }
        fit(m_backupChoice, 320);
        m_backupChoice->setVisible(m_backupChoice->topLevelItemCount() > 0);
        m_backupChoice->setCurrentItem(m_backupChoice->topLevelItem(0));
    }
    m_asSuggested->setVisible(m_backupChoice->topLevelItemCount() > 0);
    m_newestThree->setVisible(m_backupChoice->topLevelItemCount() > 0);
    m_choiceNot->setText(cleanup::whyNot(m_project, r));
    m_choiceNot->setVisible(!m_choiceNot->text().isEmpty());
    showSum();
}

void ProjectCheckDialog::suggest(int newest)
{
    const QTreeWidgetItem *at = m_backupChoice->currentItem();
    const QTreeWidgetItem *folder = at && at->parent() ? at->parent() : at;
    const cleanup::Wanted w = cleanup::suggested(m_project, m_result, &m_only);
    const auto tick = [&](const std::function<bool(const pc::Copy &c)> &goes) {
        const QSignalBlocker quiet(m_backupChoice);
        for (int f = 0; f < m_backupChoice->topLevelItemCount(); ++f) {
            QTreeWidgetItem *top = m_backupChoice->topLevelItem(f);
            if (newest > 0 && top != folder)
                continue;
            for (int i = 0; i < top->childCount(); ++i)
                if (QTreeWidgetItem *x = top->child(i); x->data(0, Qt::CheckStateRole).isValid())
                    x->setCheckState(0, goes(m_result.copies.at(x->data(0, kRow).toInt())) ? Qt::Checked : Qt::Unchecked);
        }
    };
    if (newest == 0) {
        tick([&](const pc::Copy &c) { return w.backups.contains(c.path); });
    } else {
        int stay = 0;
        tick([&](const pc::Copy &c) { return c.incomplete || c.synced || ++stay > newest; }); // (the newest first)
        // (what only one of them has stays, unless the writer ticks it as well)
        const QHash<QString, int> only = cleanup::onlyPlaceOfFiles(m_result, wanted().backups);
        tick([&, ticked = wanted().backups](const pc::Copy &c) { return ticked.contains(c.path) && !only.contains(c.path); });
    }
    showSum();
}

cleanup::Wanted ProjectCheckDialog::wanted() const
{
    cleanup::Wanted w;
    for (const QCheckBox *b : m_boxes)
        if (b->isChecked())
            w.areas << pc::Area(b->property("area").toInt());
    if (m_snapshotChoice->count() > 0)
        w.snapshots = cleanup::Wanted::Snapshots(m_snapshotChoice->currentData().toInt());
    for (int f = 0; f < m_backupChoice->topLevelItemCount(); ++f) {
        const QTreeWidgetItem *top = m_backupChoice->topLevelItem(f);
        for (int i = 0; i < top->childCount(); ++i)
            if (const QTreeWidgetItem *x = top->child(i); x->data(0, Qt::CheckStateRole).isValid() && x->checkState(0) == Qt::Checked)
                w.backups << m_result.copies.at(x->data(0, kRow).toInt()).path;
    }
    return w;
}

void ProjectCheckDialog::showSum()
{
    const cleanup::Wanted w = wanted();
    qint64 bytes = 0;
    int files = 0, words = 0;
    for (const cleanup::Thing &t : cleanup::thingsOf(m_project, m_result, w)) {
        ++files;
        bytes += t.bytes;
    }
    for (const pc::Finding &f : m_result.findings)
        words += f.words;
    {
        const QSignalBlocker quiet(m_backupChoice);
        for (int f = 0; f < m_backupChoice->topLevelItemCount(); ++f) {
            QTreeWidgetItem *top = m_backupChoice->topLevelItem(f);
            qint64 size = 0, going = 0;
            int go = 0;
            for (int i = 0; i < top->childCount(); ++i) {
                const pc::Copy &c = m_result.copies.at(top->child(i)->data(0, kRow).toInt());
                size += c.bytes;
                if (w.backups.contains(c.path)) {
                    ++go;
                    going += c.bytes;
                }
            }
            top->setText(0, tr("%1: %2 of %3 go, %4 of %5").arg(shown(top->data(0, kArea).toString()), number(go), number(top->childCount()), amount(going), amount(size)));
            top->setToolTip(0, top->text(0));
        }
    }
    QStringList l;
    l << (files > 0 ? tr("Files that go: %1, together %2.").arg(number(files), amount(bytes)) : tr("Nothing is chosen."));
    if (files > 0 && !m_result.findings.isEmpty())
        l << tr("Before that, every sentence that stands only in an old copy is kept in the project (passages: %1, words: %2).").arg(number(m_result.findings.size()), number(words));
    m_sum->setText(l.join(QLatin1Char('\n')));
    m_start->setEnabled(files > 0 && m_choiceNot->text().isEmpty());
}

void ProjectCheckDialog::showUnused()
{
    const pc::AreaSum *s = m_result.area(pc::Area::PicturesUnused);
    if (!s)
        return;
    QDialog d(this);
    d.setObjectName(QStringLiteral("cleanPictures"));
    d.setWindowTitle(tr("Pictures That Nothing Uses"));
    auto *v = new QVBoxLayout(&d);
    v->addWidget(text(tr("No text, card, object, or snapshot of the project uses these pictures any more. The backup that is made before the cleanup has them."), &d, "cleanPicturesText"));
    auto *l = new QListWidget(&d);
    l->setObjectName(QStringLiteral("cleanPictureList"));
    l->setViewMode(QListView::IconMode);
    l->setIconSize(QSize(120, 120));
    l->setGridSize(QSize(140, 160));
    l->setResizeMode(QListView::Adjust);
    l->setMovement(QListView::Static);
    v->addWidget(l, 1);
    auto *b = new QDialogButtonBox(QDialogButtonBox::Close, &d);
    connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    v->addWidget(b);
    for (const QString &rel : s->list) {
        auto *i = new QListWidgetItem(QFileInfo(rel).fileName(), l);
        i->setToolTip(shown(rel));
        i->setSizeHint(QSize(136, 156));
    }
    // (one after the other, so that the window is there at once)
    QTimer t;
    int at = 0;
    connect(&t, &QTimer::timeout, &d, [&] {
        if (at >= s->list.size()) {
            t.stop();
            return;
        }
        QByteArray data;
        if (vault::readFile(m_project->folderPath() + QLatin1Char('/') + s->list.at(at), &data))
            if (const QImage img = QImage::fromData(data); !img.isNull())
                l->item(at)->setIcon(QIcon(QPixmap::fromImage(img.scaled(120, 120, Qt::KeepAspectRatio, Qt::SmoothTransformation))));
        ++at;
    });
    t.start(0);
    d.resize(640, 460);
    d.exec();
}

// ---------------------------------------------------------------------------------------------------------------------
// the work

cleanup::Steps ProjectCheckDialog::steps()
{
    const std::shared_ptr<Work> w = m_work;
    const auto show = [this, w] {
        w->stop = m_stop;
        const QMutexLocker g(&w->lock);
        using cleanup::Stage;
        const bool counted = w->total > 0;
        QString t;
        switch (w->stage) {
        case Stage::Backup: t = tr("Making a backup of the project..."); break;
        case Stage::ReadBackup: t = tr("Reading the backup and comparing it with the project..."); break;
        case Stage::Keep: t = tr("Keeping the old passages in the project..."); break;
        case Stage::Move: t = tr("Putting the files aside: %1 of %2").arg(number(w->done), number(w->total)); break;
        case Stage::Count: t = counted ? tr("Reading everything once more: copy %1 of %2").arg(number(w->done + 1), number(w->total)) : tr("Reading everything once more..."); break;
        case Stage::Back: t = tr("Bringing the files back: %1 of %2").arg(number(w->done), number(w->total)); break;
        case Stage::Delete: t = tr("Deleting: %1 of %2").arg(number(w->done), number(w->total)); break;
        }
        if (m_stop && w->stage != Stage::Back)
            t = tr("Stopping...");
        m_workDoing->setText(t);
        m_workBar->setMaximum(w->total);
        m_workBar->setValue(w->done);
        m_close->setEnabled(w->stage != Stage::Back);
    };
    cleanup::Steps s;
    s.aside = [this, show](const std::function<void()> &work) { aside(work, show); };
    s.progress = [this, w, show](cleanup::Stage stage, int done, int total, const QString &what) {
        {
            const QMutexLocker g(&w->lock);
            w->stage = stage;
            w->done = qMax(0, done);
            w->total = qMax(0, total);
            w->what = what;
        }
        if (QThread::currentThread() == thread()) {
            show();
            QApplication::processEvents();
            w->stop = m_stop;
        }
        return !w->stop.load();
    };
    s.wait = [this, show](const std::function<bool()> &there) {
        QElapsedTimer t;
        t.start();
        while (!there() && !m_stop && t.elapsed() < 120000) {
            QApplication::processEvents(QEventLoop::AllEvents, 50);
            show();
            QThread::msleep(20);
        }
        return there();
    };
    return s;
}

void ProjectCheckDialog::work(const QString &head, const std::function<void()> &what)
{
    m_work = std::make_shared<Work>();
    m_workHead->setText(head);
    m_workDoing->clear();
    m_workBar->setMaximum(0);
    m_pages->setCurrentIndex(Working);
    setRunning(true);
    what();
    m_close->setEnabled(true);
    setRunning(false);
    emit changed();
}

cleanup::Outcome ProjectCheckDialog::cleanUp(const cleanup::Wanted &w)
{
    cleanup::Outcome out;
    if (m_running)
        return out;
    m_said->clear();
    const pc::Result before = m_result;
    work(tr("Cleaning up"), [&] { out = cleanup::cleanUp(m_project, options(), before, w, steps()); });
    if (!out.ok) {
        // (the collection may have more now than the look knew: it is made anew before the next try)
        m_result = pc::Result();
        go(Start);
        m_said->setText(tr("The project was not cleaned up. %1").arg(out.error) + QLatin1Char('\n')
                        + (out.first.isEmpty() || out.back ? tr("Every file is where it was.") : tr("The files that are not back lie in: %1").arg(shown(out.first))));
        return out;
    }
    m_result = out.after;
    showResult();
    int own = 0, backups = 0;
    for (const QString &p : cleanup::placesOf(out.first))
        for (const cleanup::Aside::File &f : cleanup::readPlace(p).files)
            ++(f.project ? own : backups);
    QStringList l;
    l << tr("Done. Files that were put aside: %1, together %2 (%3 backups, %4 files of the project).").arg(number(out.moved.files), amount(out.moved.bytes), number(backups), number(own));
    if (out.passages > 0)
        l << tr("Passages that are now kept in the project's collection: %1. They are under \"Old Passages\".").arg(number(out.passages));
    l << tr("Everything was read once more: every sentence of what was put aside is in the project or in its collection.");
    if (!out.moved.left.isEmpty())
        l << tr("Files that stayed where they were: %1. The first: %2").arg(number(out.moved.left.size()), out.moved.left.first());
    l << tr("The space on the disk is free once you delete the files for good. Until then, Undo the Cleanup... brings them back.");
    showCleanups();
    fillCleanups(out.first);
    m_report->setText(l.join(QLatin1Char('\n')));
    return out;
}

cleanup::Report ProjectCheckDialog::undo(const QString &first)
{
    cleanup::Report r;
    if (m_running)
        return r;
    work(tr("Undoing the cleanup"), [&] { r = cleanup::undo(m_project, first, steps()); });
    m_result = pc::Result(); // (it does not know the files that came back)
    showCleanups();
    QStringList l;
    l << (r.ok && r.waiting > 0 ? tr("Files that are back where they were: %1, together %2. The collection \"Old Passages\" stays.").arg(number(r.files), amount(r.bytes)) + QLatin1Char('\n') + staysAside(r.waiting)
          : r.ok ? tr("Everything is back where it was (files: %1, together %2). The collection \"Old Passages\" stays.").arg(number(r.files), amount(r.bytes))
               : tr("Files that are back: %1. Not all could be brought back; they still lie where they were put aside.").arg(number(r.files)));
    if (!r.error.isEmpty())
        l << r.error;
    l += r.left.mid(0, 5);
    m_report->setText(l.join(QLatin1Char('\n')));
    return r;
}

cleanup::Outcome ProjectCheckDialog::deleteForGood(const QString &first)
{
    cleanup::Outcome out;
    if (m_running)
        return out;
    work(tr("Deleting what was put aside"), [&] { out = cleanup::deleteAside(m_project, options(), first, steps()); });
    m_result = pc::Result();
    showCleanups();
    QStringList l;
    l << (out.ok ? tr("Files deleted for good: %1, together %2.").arg(number(out.moved.files), amount(out.moved.bytes))
          : out.moved.files > 0 ? tr("Files deleted for good: %1, together %2. The others are still there. %3").arg(number(out.moved.files), amount(out.moved.bytes), out.error)
                                : tr("Nothing was deleted. %1").arg(out.error));
    if (out.passages > 0)
        l << tr("Before that, more passages were kept in the project's collection: %1.").arg(number(out.passages));
    m_report->setText(l.join(QLatin1Char('\n')));
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------
// the cleanups that were made

void ProjectCheckDialog::showCleanups()
{
    m_report->setText(tr("What a cleanup put aside lies in a folder beside the backups. You can bring it back, or delete it for good."));
    fillCleanups();
    go(Cleanups);
}

void ProjectCheckDialog::fillCleanups(const QString &chosen)
{
    QStringList folders{m_backupFolder};
    for (const QString &p : std::as_const(m_places))
        folders << (m_single.contains(p) ? QFileInfo(p).absolutePath() : p);
    m_cleanups = cleanup::asidesOf(m_project->folderPath(), m_projectId, folders);
    m_cleanupList->clear();
    const QString device = backup::deviceCode();
    for (int n = 0; n < m_cleanups.size(); ++n) {
        const cleanup::Aside &a = m_cleanups.at(n);
        qint64 bytes = 0;
        int files = 0;
        for (const QString &p : QStringList{a.place} + a.others) {
            const cleanup::Aside x = p == a.place ? a : cleanup::readPlace(p);
            files += int(x.files.size());
            bytes += x.bytes();
        }
        const QString state = a.device != device ? tr("Of another device")
            : a.state == cleanup::Aside::Moving  ? tr("Cut off")
            : a.state == cleanup::Aside::Deleting ? tr("Partly deleted")
            : a.until <= QDateTime::currentDateTime() ? tr("Waits for your answer")
                                                      : tr("Put aside");
        auto *i = new QTreeWidgetItem(m_cleanupList, {day(a.when), number(files), amount(bytes), a.until.toString(QStringLiteral("yyyy-MM-dd")), state, shown(a.place)});
        i->setData(0, kRow, n);
        i->setToolTip(5, shown(a.place));
        for (int k : {1, 2})
            i->setTextAlignment(k, Qt::AlignRight | Qt::AlignVCenter);
        if (n == 0 || a.place == chosen)
            m_cleanupList->setCurrentItem(i);
    }
    fit(m_cleanupList, 300);
    if (m_cleanups.isEmpty()) {
        m_cleanupWhat->setText(tr("Nothing is put aside."));
        for (QPushButton *b : {m_undo, m_delete, m_showFolder})
            b->setEnabled(false);
    }
}

const cleanup::Aside *ProjectCheckDialog::chosenCleanup() const
{
    const QTreeWidgetItem *i = m_cleanupList->currentItem();
    const int n = i ? i->data(0, kRow).toInt() : -1;
    return n >= 0 && n < m_cleanups.size() ? &m_cleanups.at(n) : nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// the questions

namespace {

// Cancel is what Enter and Esc do
bool agreed(QWidget *parent, const char *name, const QString &title, const QString &question, const QString &more, const QString &yes)
{
    QMessageBox box(QMessageBox::Question, title, question, QMessageBox::NoButton, parent);
    box.setObjectName(QLatin1String(name));
    box.setInformativeText(more);
    QPushButton *b = box.addButton(yes, QMessageBox::AcceptRole);
    b->setObjectName(QStringLiteral("yes"));
    QPushButton *no = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(no);
    box.setEscapeButton(no);
    box.exec();
    return box.clickedButton() == b;
}

} // namespace

void ProjectCheckDialog::askAndCleanUp()
{
    const cleanup::Wanted w = wanted();
    const QList<cleanup::Thing> things = cleanup::thingsOf(m_project, m_result, w);
    if (things.isEmpty())
        return;
    qint64 bytes = 0;
    for (const cleanup::Thing &t : things)
        bytes += t.bytes;
    QStringList l;
    l << tr("First, Quillbinder makes a backup and compares it with the project. Then it keeps every sentence that stands only in an old copy in the project's collection \"Old Passages\". Only then do the files go into a folder beside the backups.")
      << tr("At the end everything is read once more. If a single sentence is missing, all files go back by themselves.")
      << tr("Nothing is deleted. You can undo it for %1 days, and after that Quillbinder asks you.").arg(cleanup::kDays);
    qint64 lostBytes = 0;
    if (const int n = cleanup::lostWith(m_result, w.backups, &lostBytes); n > 0)
        l << tr("Pictures and other files that no other copy of the project has are among them: %1, %2. The project itself does not have them any more.").arg(number(n), amount(lostBytes));
    // (a folder where no backup stays: the writer should know which ones are left)
    QStringList empty;
    for (const pc::Copy &c : std::as_const(m_result.copies))
        if (c.backup && !c.aside && !empty.contains(c.folder) && QDir::cleanPath(c.folder) != QDir::cleanPath(m_backupFolder)
            && std::none_of(m_result.copies.cbegin(), m_result.copies.cend(), [&](const pc::Copy &x) { return x.backup && !x.aside && x.folder == c.folder && x.state == pc::Copy::Compared && !w.backups.contains(x.path); }))
            empty << c.folder;
    for (const QString &f : std::as_const(empty))
        l << tr("No backup stays in this folder: %1. When the drive with the others fails, there is none.").arg(shown(f));
    if (agreed(this, "cleanQuestion", tr("Clean Up"), tr("Put the chosen files aside? (Files: %1, together %2)").arg(number(things.size()), amount(bytes)), l.join(QStringLiteral("\n\n")), tr("Clean Up")))
        cleanUp(w);
}

void ProjectCheckDialog::askAndUndo()
{
    const cleanup::Aside *a = chosenCleanup();
    if (!a)
        return;
    const QString first = a->place;
    QStringList l{tr("Every file goes back to where it was. A file that has taken its place meanwhile is not written over. The collection \"Old Passages\" stays as it is.")};
    if (a->device != backup::deviceCode())
        l << tr("Another device made this cleanup. Its files of the project come into this device's folder of the project.");
    if (const int n = cleanup::waitsForSharing(m_project, first); n > 0)
        l << staysAside(n);
    if (agreed(this, "cleanUndoQuestion", tr("Undo the Cleanup"), tr("Undo the cleanup of %1?").arg(day(a->when)), l.join(QStringLiteral("\n\n")), tr("Undo the Cleanup")))
        undo(first);
}

void ProjectCheckDialog::askAndDelete()
{
    const cleanup::Aside *a = chosenCleanup();
    if (!a)
        return;
    const QString first = a->place;
    qint64 bytes = 0;
    int files = 0;
    for (const QString &p : QStringList{a->place} + a->others) {
        const cleanup::Aside x = cleanup::readPlace(p);
        files += int(x.files.size());
        bytes += x.bytes();
    }
    QStringList l{tr("They do not go to the Trash, and nothing can bring them back."),
                  tr("Quillbinder reads them once more before that. A sentence that only they have goes into the project's collection \"Old Passages\" first.")};
    if (a->lost > 0)
        l << tr("Pictures and other files that no other copy of the project has are among them: %1. They are gone then.").arg(number(a->lost));
    if (agreed(this, "cleanDeleteQuestion", tr("Delete for Good"), tr("Delete the files for good? (Files: %1, together %2)").arg(number(files), amount(bytes)), l.join(QStringLiteral("\n\n")), tr("Delete for Good")))
        deleteForGood(first);
}

void ProjectCheckDialog::dropKept()
{
    const pc::Finding *f = passage();
    if (!f || !f->kept.isValid())
        return;
    if (!agreed(this, "cleanDropQuestion", tr("Delete From the Collection"), tr("Delete this passage from the project's collection, %1 words?").arg(number(f->words)),
                tr("When a backup or a snapshot still has it, it stays there. A later cleanup does not bring these sentences into the collection again."), tr("Delete")))
        return;
    QString why;
    if (!oldpassages::drop(m_project->folderPath(), *f, QDateTime::currentDateTime(), &why)) {
        QMessageBox::warning(this, tr("Delete From the Collection"), why);
        return;
    }
    m_result.kept.removeAt(f - m_result.kept.constData());
    showPassages();
}

} // namespace qb
