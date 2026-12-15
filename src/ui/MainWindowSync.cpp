// A project in a folder that a sync program (OneDrive, Dropbox, Nextcloud, Syncthing ...) keeps
// the same on several computers (0.64): the lock that names the computer that has the project
// open, the notice when another computer takes it over, the versions kept on conflicts, and the
// texts whose files have not arrived yet. Works on files only (core/SyncSafety.h), whatever
// the sync program is.
#include "ui/MainWindow.h"
#include "ui/BinderPanel.h"
#include "ui/EditorPane.h"
#include "core/BinderModel.h"
#include "core/TestSwitches.h"

#include "core/DocumentStore.h"
#include "core/Platform.h"
#include "core/SyncSafety.h"
#include "core/WorkMarks.h"

#include "AppInfo.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QApplication>
#include <QPointer>
#include <QTimer>

namespace qb {

namespace {

QString localTime(const QDateTime &utc)
{
    return utc.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

QString ago(const QDateTime &utc)
{
    const qint64 mins = utc.secsTo(QDateTime::currentDateTimeUtc()) / 60;
    if (mins < 1)
        return QObject::tr("less than a minute ago");
    if (mins < 120)
        return QObject::tr("%n minute(s) ago", nullptr, int(mins));
    return localTime(utc);
}

} // namespace

QStringList MainWindow::lockFilesFor(const Project *p) const
{
    QStringList out;
    if (!p)
        return out;
    out << p->settingsDir() + QLatin1String("/lock");
    // a project in Scrivener format: its working copy is on this computer; the .scriv, which a
    // sync program may carry, gets a lock of this program too (Scrivener does not read it)
    if (!p->scrivenerPath.isEmpty())
        out << p->scrivenerPath + QLatin1String("/quillbinder.lock");
    return out;
}

// Why the lock only warns and does not block: docs/design-decisions.md, entry 1.
bool MainWindow::confirmLock(const QString &lockFile)
{
    const syncsafe::LockInfo l = syncsafe::readLock(lockFile);
    const syncsafe::LockState st = syncsafe::judge(l, syncsafe::staleAfterSeconds(), platform::processAlive);
    QString text;
    const char *name = "";
    bool openIsDefault = false;
    switch (st) {
    case syncsafe::LockState::None:
    case syncsafe::LockState::Ours:
    case syncsafe::LockState::LeftOverHere:
        return true;
    case syncsafe::LockState::OtherWindow:
        name = "lockOtherWindow";
        text = tr("This project is open in another %1 window on this computer.\n\nOpening it twice can lose changes. "
                  "Open it anyway?")
                   .arg(QStringLiteral(QB_APP_NAME));
        break;
    case syncsafe::LockState::OtherDevice:
        name = "lockOtherDevice";
        text = tr("This project is open on the computer “%1”%2 since %3 (its last sign of life: %4).\n\n"
                  "If it is open here as well, the two computers can overwrite each other's work. Close it there "
                  "first and let your sync program finish, then open it here.")
                   .arg(l.device, l.user.isEmpty() ? QString() : tr(" (user %1)").arg(l.user),
                        l.opened.isValid() ? localTime(l.opened) : tr("an unknown time"), ago(l.alive));
        break;
    case syncsafe::LockState::OtherDeviceStale:
        name = "lockLeftOver";
        openIsDefault = true;
        text = tr("This project was not closed on the computer “%1”: its last sign of life there was %2.\n\n"
                  "If the project is closed there, or that computer is switched off, open it here. Let your sync "
                  "program finish first.")
                   .arg(l.device, localTime(l.alive));
        break;
    }
    QMessageBox box(QMessageBox::Warning, tr("Open Project"), text, QMessageBox::NoButton, this);
    box.setObjectName(QLatin1String(name));
    QPushButton *open = box.addButton(openIsDefault ? tr("Open") : tr("Open Anyway"), QMessageBox::AcceptRole);
    open->setObjectName(QStringLiteral("lockOpen"));
    QPushButton *cancel = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(openIsDefault ? open : cancel);
    box.exec();
    return box.clickedButton() == open;
}

void MainWindow::takeLocks()
{
    m_lockOpened = QDateTime::currentDateTimeUtc();
    m_lockLost = false;
    m_lockWriteTold = false;
    for (const QString &f : lockFilesFor(m_project.get()))
        if (!syncsafe::writeLock(f, m_lockOpened))
            lockNotWritten(f);
    if (!m_lockTimer) {
        m_lockTimer = new QTimer(this);
        connect(m_lockTimer, &QTimer::timeout, this, [this] { renewLocks(true); });
    }
    m_lockTimer->start(syncsafe::renewIntervalMs());
    startWorkMarks();   // 0.92.0: the shown lock
}

void MainWindow::renewLocks(bool write)
{
    if (!m_project || m_lockLost)
        return;
    for (const QString &f : lockFilesFor(m_project.get())) {
        const syncsafe::LockInfo l = syncsafe::readLock(f);
        const syncsafe::LockState st = syncsafe::judge(l, syncsafe::staleAfterSeconds(), platform::processAlive);
        if (st == syncsafe::LockState::OtherDevice || st == syncsafe::LockState::OtherWindow) {
            // another computer (or window) opened the project while it is open here
            m_lockLost = true;
            if (m_lockTimer)
                m_lockTimer->stop();
            auto *box = new QMessageBox(QMessageBox::Warning, tr("Project Opened Elsewhere"),
                                        tr("The project was opened on the computer “%1” at %2 while it is open here.\n\n"
                                           "Work on it on one computer at a time: changes made on both can get in each "
                                           "other's way. Your changes up to now are saved. Close the project here?")
                                            .arg(l.device, l.opened.isValid() ? localTime(l.opened) : ago(l.alive)),
                                        QMessageBox::NoButton, this);
            box->setAttribute(Qt::WA_DeleteOnClose);
            box->setObjectName(QStringLiteral("lockTakenNotice"));
            QPushButton *close = box->addButton(tr("Close the Project Here"), QMessageBox::AcceptRole);
            close->setObjectName(QStringLiteral("lockTakenClose"));
            QPushButton *keep = box->addButton(tr("Keep Working"), QMessageBox::RejectRole);
            box->setDefaultButton(keep);
            box->setEscapeButton(keep);
            connect(box, &QMessageBox::buttonClicked, this, [this, close](QAbstractButton *b) {
                if (b == close)
                    QTimer::singleShot(0, this, [this] { closeProject(); });
            });
            showWithoutTakingKeys(box, keep);
            return;
        }
        if ((write || !l.exists) && !syncsafe::writeLock(f, m_lockOpened))
            lockNotWritten(f);
    }
}

// 0.65.0 (audit F13): the mark "open here" could not be written: another computer would open the project without a
// warning. Said once per opening (the saves into the same folder usually fail too and are reported themselves).
void MainWindow::lockNotWritten(const QString &file)
{
    m_lastLockProblem = file;
    if (m_lockWriteTold)
        return;
    m_lockWriteTold = true;
    const QString msg = tr("The project could not be marked as open on this computer (%1 could not be written). Another "
                           "computer that opens it through your sync folder will not be warned. Check that the project "
                           "folder is writable and the disk is not full.")
                            .arg(QDir::toNativeSeparators(file));
    showStatusNote(msg, 15000);
    if (QB_TEST_ENV_SET("QB_NO_DIALOGS"))
        return;
    auto *box = new QMessageBox(QMessageBox::Warning, tr("Project Not Marked as Open"), msg, QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName(QStringLiteral("lockWriteNotice"));
    showWithoutTakingKeys(box, box->button(QMessageBox::Ok));
}

void MainWindow::releaseLocks()
{
    if (m_lockTimer)
        m_lockTimer->stop();
    // 0.92.0 (the shown lock): this device's list goes with its lock
    if (m_workDebounce)
        m_workDebounce->stop();
    if (m_workPoll)
        m_workPoll->stop();
    for (const QString &f : lockFilesFor(m_project.get())) {
        workmarks::removeOwn(f);
        syncsafe::removeOwnLock(f);
    }
    m_workWritten.clear();
    m_workWrittenOnce = false;
    m_binder->setLockMarks({});
}

// ---------------------------------------------------------------- the shown lock (0.92.0)
// This device says which documents it has open or has changed since it opened the project (core/WorkMarks.h), and
// the binder marks the documents other devices say so about with a padlock. Written a few seconds after the list
// changed, and only then; read when the project is opened and every half minute (reading writes nothing).

void MainWindow::startWorkMarks()
{
    if (m_liveSync) // 0.99.0 (Live Sync): a shared project has Live Sync's own marks; nothing is written beside it
        return;
    if (!m_workDebounce) {
        m_workDebounce = new QTimer(this);
        m_workDebounce->setSingleShot(true);
        connect(m_workDebounce, &QTimer::timeout, this, [this] { writeWorkMarks(); });
        m_workPoll = new QTimer(this);
        connect(m_workPoll, &QTimer::timeout, this, [this] {
            // a device that lost the lock and keeps working shows its own sign of life (the lock's is the other's now)
            if (m_lockLost && m_workWrittenOnce && m_workAlive.isValid() && m_workAlive.msecsTo(QDateTime::currentDateTimeUtc()) >= syncsafe::renewIntervalMs())
                writeWorkMarks(true);
            readWorkMarks();
        });
    }
    bool ok = false;
    const int debounce = QB_TEST_ENV_INT("QB_WORK_MARKS_MS", &ok);
    m_workDebounce->setInterval(ok && debounce > 0 ? debounce : 5000);
    m_workPoll->start(ok && debounce > 0 ? qMax(debounce, 200) : 30000);
    m_workWritten.clear();
    m_workWrittenOnce = false;
    readWorkMarks();
    noteWorkChange();
}

void MainWindow::noteWorkChange()
{
    if (m_project && m_workDebounce && !m_workDebounce->isActive())
        m_workDebounce->start();
}

QStringList MainWindow::workDocs() const
{
    QSet<QString> ids = m_changedSinceOpen;
    for (EditorPane *pane : m_panes)
        if (pane && pane->isVisible())
            if (BinderItem *it = pane->currentItem())
                ids.insert(it->id);
    QStringList out;
    for (const QString &id : std::as_const(ids)) {
        BinderItem *it = m_project ? m_project->item(id) : nullptr;
        if (it && !m_project->isInTrash(it))
            out << id;
    }
    out.sort();
    return out;
}

void MainWindow::writeWorkMarks(bool renew)
{
    if (m_liveSync) // 0.99.0 (Live Sync): a shared project has Live Sync's own marks; nothing is written beside it
        return;
    if (!m_project)
        return;
    const QStringList docs = workDocs();
    if (!renew && m_workWrittenOnce && docs == m_workWritten)
        return;   // the same list: nothing for a sync program to carry
    for (const QString &f : lockFilesFor(m_project.get()))
        workmarks::write(f, m_lockOpened, docs);   // (a failure is not told: the lock's own notice covers the folder)
    m_workWritten = docs;
    m_workWrittenOnce = true;
    m_workAlive = QDateTime::currentDateTimeUtc();
}

void MainWindow::readWorkMarks()
{
    if (m_liveSync) // 0.99.0 (Live Sync): a shared project has Live Sync's own marks; nothing is written beside it
        return;
    if (!m_project)
        return;
    QHash<QString, QString> tips;
    QHash<QString, QStringList> folders;   // folder id -> the devices that work inside
    for (const QString &f : lockFilesFor(m_project.get())) {
        for (const workmarks::Entry &e : workmarks::others(f, syncsafe::staleAfterSeconds())) {
            const QString since = e.opened.isValid() ? localTime(e.opened) : ago(e.alive);
            for (const QString &id : e.docs) {
                BinderItem *it = m_project->item(id);
                if (!it)
                    continue;
                const QString line = tr("“%1” has this document open or has changed it (it opened the project at %2).").arg(e.device, since);
                if (!tips.value(id).contains(line))
                    tips[id] = tips.value(id).isEmpty() ? line : tips.value(id) + QLatin1Char('\n') + line;
                for (BinderItem *up = it->parent; up && up != m_project->root(); up = up->parent)
                    if (!folders[up->id].contains(e.device))
                        folders[up->id] << e.device;
            }
        }
    }
    const QString hint = tr("A hint only: nothing is blocked. It can be some minutes old, as your sync program carries it.");
    for (auto it = tips.begin(); it != tips.end(); ++it)
        it.value() += QLatin1Char('\n') + hint;
    for (auto it = folders.cbegin(); it != folders.cend(); ++it)
        if (!tips.contains(it.key()))
            tips.insert(it.key(), tr("“%1” works on documents in here.").arg(it.value().join(tr("” and “"))) + QLatin1Char('\n') + hint);
    m_binder->setLockMarks(tips);
}

void MainWindow::connectSyncSafety(Project *p)
{
    connect(p, &Project::conflictKept, this, [this](const QString &itemId, const QString &what, const QString &copy, bool snapshot) {
        BinderItem *it = m_project && !itemId.isEmpty() ? m_project->item(itemId) : nullptr;
        QString line = it ? QStringLiteral("• “%1” (%2)").arg(it->title, what) : QStringLiteral("• %1").arg(what);
        if (snapshot)
            line += QLatin1String(": ") + tr("a snapshot of the document");
        if (!copy.isEmpty())
            line += (snapshot ? tr(", and ") : QStringLiteral(": ")) + tr("a copy in %1").arg(QDir::toNativeSeparators(copy));
        m_conflictNotes << line;
        QTimer::singleShot(0, this, &MainWindow::showConflictNotice);
    });
    connect(p, &Project::saved, this, [this] { renewLocks(false); });
    // 0.92.0: the fixed mind map is released when its item goes into the Trash or is deleted, and the bar and the
    // tab's line follow its title
    auto recheck = [this] { QTimer::singleShot(0, this, [this] { if (m_project && !m_fixedMindMapId.isEmpty()) applyFixedMindMap(); }); };
    connect(p->model(), &QAbstractItemModel::rowsMoved, this, recheck);
    connect(p->model(), &QAbstractItemModel::rowsRemoved, this, recheck);
    connect(p->model(), &QAbstractItemModel::rowsInserted, this, recheck);
    connect(p->model(), &QAbstractItemModel::modelReset, this, recheck);
    connect(p->model(), &QAbstractItemModel::dataChanged, this, recheck);
    connect(p->docs(), &DocumentStore::missingFile, this, [this](const QString &id, const QString &) {
        BinderItem *it = m_project ? m_project->item(id) : nullptr;
        showStatusNote(tr("“%1”: its text has not arrived on this computer yet; it is shown empty and "
                                    "cannot be edited until the project is opened again.")
                                     .arg(it ? it->title : id),
                                 15000);
    });
    const QStringList missing = p->docs()->textsNotArrived();
    if (!missing.isEmpty()) {
        QStringList titles;
        for (const QString &id : missing.mid(0, 8))
            if (BinderItem *it = p->item(id))
                titles << QStringLiteral("• ") + it->title;
        if (missing.size() > 8)
            titles << tr("... and %n more", nullptr, int(missing.size() - 8));
        auto *box = new QMessageBox(QMessageBox::Warning, tr("Open Project"),
                                    tr("%n document(s) of this project have text, but their files are not on this computer "
                                       "(yet). Most likely your sync program has not finished.\n\n%1\n\nThey are shown "
                                       "empty, cannot be edited and are never saved over. Close the project, wait until "
                                       "the sync program is done, then open it again.",
                                       nullptr, int(missing.size()))
                                        .arg(titles.join(QLatin1Char('\n'))),
                                    QMessageBox::Ok, this);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setObjectName(QStringLiteral("notArrivedNotice"));
        box->open();
    }
}

// 0.92.0: the notice can be turned off until the program quits (its button). The other versions are still kept; only
// the window stays away. Not saved anywhere: the next start shows it again.
static bool s_conflictNoticeOff = false;

bool MainWindow::conflictNoticeOff() { return s_conflictNoticeOff; }
void MainWindow::setConflictNoticeOff(bool off) { s_conflictNoticeOff = off; }

void MainWindow::showConflictNotice()
{
    if (m_conflictNotes.isEmpty())
        return;
    const QStringList lines = m_conflictNotes;
    m_conflictNotes.clear();
    if (s_conflictNoticeOff)
        return;
    auto *box = new QMessageBox(QMessageBox::Information, tr("Other Versions Kept"),
                                tr("Some files of the project were changed elsewhere (on another computer through your "
                                   "sync program, or by another program) after %1 read them, and were changed here as well. "
                                   "The other versions were kept before your changes were saved:\n\n%2\n\nA snapshot can be "
                                   "compared with the text in the inspector's Snapshots tab. To avoid this, work on the "
                                   "project on one computer at a time.")
                                    .arg(QStringLiteral(QB_APP_NAME), lines.join(QLatin1Char('\n'))),
                                QMessageBox::Ok, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName(QStringLiteral("conflictNotice"));
    QPushButton *quiet = box->addButton(tr("Don't Show Again Until %1 Is Closed").arg(QStringLiteral(QB_APP_NAME)),
                                        QMessageBox::ActionRole);
    quiet->setObjectName(QStringLiteral("conflictNoticeOff"));
    quiet->setToolTip(tr("Other versions are still kept; only this notice stays away until you quit the program."));
    connect(quiet, &QPushButton::clicked, box, [] { s_conflictNoticeOff = true; });
    showWithoutTakingKeys(box, box->button(QMessageBox::Ok));
}

// 0.64.2: a notice that comes after a save, while the writer may be typing, does not take the keys: it is shown
// beside the window (not modal, not made the active window), so the next keys still go into the text, and a Space
// meant for the text cannot press a button (before, the keys went into the notice, and a Space pressed the
// focused button: "Close the Project Here" closed the project, and the typing after it went nowhere: X-10).
void MainWindow::showWithoutTakingKeys(QMessageBox *box, QAbstractButton *safe)
{
    box->setWindowModality(Qt::NonModal);
    box->setAttribute(Qt::WA_ShowWithoutActivating);
#ifdef Q_OS_ANDROID
    // an app's windows share its one screen there, and a window shown is brought forward and takes the keys (the tablet's
    // care for windows does so, so that no window stays hidden behind the main window): a Space meant for the text pressed
    // the notice's button. The notice lies inside the main window instead, over the lower right corner of its window parts;
    // the keys stay where the writer types, and a tap on its buttons works as before
    Q_UNUSED(safe)
    QPointer<QWidget> had = QApplication::focusWidget();
    box->setOption(QMessageBox::Option::DontUseNativeDialog);
    box->setWindowFlags(Qt::Widget);
    box->setAutoFillBackground(true);
    box->setStyleSheet(QStringLiteral("QMessageBox { border: 1px solid palette(mid); }"));
    box->adjustSize();
    const QRect area = centralWidget() ? centralWidget()->geometry() : rect();
    box->move(qMax(area.left(), area.right() - box->width() - 16), qMax(area.top(), area.bottom() - box->height() - 16));
    box->show();
    box->raise();
    // (Android 0.106.0, found by v0700 on the tablet: the shown notice had the keyboard all the same) the keys go back to where the
    // writer typed, now and once the notice has taken its place
    const auto giveBack = [box, had] {
        if (had && had != box && !box->isAncestorOf(had) && QApplication::focusWidget() != had)
            had->setFocus(Qt::OtherFocusReason);
    };
    giveBack();
    QTimer::singleShot(0, box, giveBack);
#else
    box->show();
    if (safe)
        safe->setFocus(Qt::OtherFocusReason);   // when the writer does go to the notice
#endif
}

} // namespace qb
