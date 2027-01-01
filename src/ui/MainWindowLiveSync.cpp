#include "ui/MainWindowLiveSync.h"
#include "core/TestSwitches.h"
#include "core/PathSafety.h"
#include "ui/CoOpWindow.h"

#include "core/Launcher.h"   // (0.104.0, item 232: on every system)
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "core/RevisionMarks.h"
#include "core/StoryBoard.h"
#include "core/collab/LocalLink.h"
#include "core/collab/Gate.h"
#include "core/collab/HandToServer.h"
#include "core/collab/OpApply.h"
#include "core/collab/PathClass.h"
#include "core/collab/TakeIn.h"
#include "core/collab/Service.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/SafeSave.h"
#include "text/ProjectFontFiles.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/ProjectCrypto.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/CompareDialog.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/LiveSyncUi.h"
#include "ui/LiveSyncWallet.h"
#include "import/Compare.h"
#include "import/CompareFiles.h"
#include "ui/MainWindow.h"
#include "ui/MindMapDoc.h"
#include "ui/ProjectCryptoUi.h"
#include "ui/NetStatusIcons.h"
#include "ui/ProjectFonts.h"
#include "ui/ProjectQuestions.h"
#include "ui/ToolHost.h"
#include "ui/Corkboard.h"
#include "ui/EditorPane.h"
#include "ui/Inspector.h"
#include "ui/Outliner.h"
#include "ui/TextEditor.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QDateTime>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QTextCursor>
#include <QTimer>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QVBoxLayout>

namespace qb {

namespace {
collab::Service *g_inProcess = nullptr;
bool g_keepHosting = false;
}

namespace ui {
void setInProcessLiveSyncService(collab::Service *service) { g_inProcess = service; }
collab::Service *inProcessLiveSyncService() { return g_inProcess; }
void setLiveSyncKeepHosting(bool on) { g_keepHosting = on; }
bool liveSyncKeepHosting() { return g_keepHosting || livesync::prefKeepHosting(); } // (the writer's choice in the options; a window tells it to the service it attaches to)
QString liveSyncDir() { return g_inProcess ? g_inProcess->dir() : collab::net::DeviceIdentity::standardDir(); }
} // namespace ui

// ---------------------------------------------------------------- MainWindow's side

// Whether the project's folder is one this device shares or has joined (the registry says; a program that never shared
// anything has no registry and goes on as it did)
// The service this window is a window of: the in-process service of the program when the window was made (it stays this window's
// when the program's pointer is changed meanwhile: the suites run several services in one process), else the program's.
collab::Service *MainWindow::liveSyncService() const
{
    if (auto *s = qobject_cast<collab::Service *>(m_liveSyncService.data()))
        return s;
    return ui::inProcessLiveSyncService();
}

// rc8 (item 274): the window's service runs (one switched off in this session is still there, stopped)
bool MainWindow::liveSyncRunning() const
{
    collab::Service *s = liveSyncService();
    return s && s->isRunning();
}

// the folder of the list of the projects that this device shares or has joined (registry.json)
QString MainWindow::liveSyncListDir() const { return liveSyncService() ? liveSyncService()->dir() : ui::liveSyncDir(); }

void MainWindow::cannotOpen(const QString &folder, const QString &why)
{
    collab::RegistryEntry e;
    const QString dir = liveSyncListDir();
    const bool copy = m_liveSyncUi && QFileInfo::exists(dir + QStringLiteral("/registry.json")) && collab::Registry(dir).findByFolder(QDir::cleanPath(folder), &e) && !e.host && !e.stopped;
    if (!copy) {
        if (!why.isEmpty())
            QMessageBox::warning(this, tr("Open Project"), why);
        return;
    }
    livesync::liveSyncControl().noteCannotOpen(e.uuid, true);
    QMessageBox box(QMessageBox::Warning, tr("Open Project"), why.isEmpty() ? tr("This device cannot open its copy of \"%1\".").arg(e.title) : why, QMessageBox::Close, this);
    box.setObjectName(QStringLiteral("joinedCannotOpen"));
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(tr("%1 shares the project, and this device has joined it. To get a new copy, press Join a Project..., choose the project in the list, press Leave... and then join "
                              "it once more.")
                                   .arg(e.hostName.isEmpty() ? tr("Another device") : e.hostName)
                               + (QFileInfo(folder).isDir() ? QLatin1Char(' ') + tr("Nothing in the folder of this copy is deleted.") : QString()));
    QPushButton *join = box.addButton(tr("Join a Project..."), QMessageBox::ActionRole);
    join->setObjectName(QStringLiteral("joinedCannotOpenJoin"));
    box.setDefaultButton(QMessageBox::Close);
    box.exec();
    if (box.clickedButton() == join)
        m_liveSyncUi->openJoin(e.uuid);
}

bool MainWindow::liveSyncShared(const QString &projectFile, bool *hostedHere, QString *hostName) const
{
    if (hostedHere)
        *hostedHere = false;
    if (hostName)
        hostName->clear();
    const QString dir = liveSyncListDir();
    if (!QFileInfo::exists(dir + QStringLiteral("/registry.json")))
        return false;
    collab::Registry reg(dir);
    collab::RegistryEntry e;
    if (!reg.findByFolder(QFileInfo(projectFile).absolutePath(), &e))
        return false;
    if (hostedHere)
        *hostedHere = e.host;
    if (hostName)
        *hostName = e.hostName;
    return true;
}

collab::Follower *MainWindow::liveSyncFollower() const { return m_liveSync ? m_liveSync->client()->follower() : m_offFollower.get(); }

// 0.99.0 (AU-15): with Live Sync turned off a copy of another device's project is read-only: it opens without a service (no
// listening, no announcing, no connections); the follower here only keeps every write away from the shared files. (0.103.1, item 222:
// a project that this device hosts opens as any project, see openProject; the note of a copy names the device that hosts it.)
void MainWindow::liveSyncOpenWithoutService(bool notStarted, const QString &hostName)
{
    m_offFollower = std::make_shared<collab::Follower>();
    const QString host = hostName.trimmed().isEmpty() ? tr("another device") : hostName.trimmed();
    // 0.103.0 (item 212): switched on, but it could not start (the key store's password or the PIN was not given)
    const QString why = notStarted ? tr("Live Sync could not start. Close this shared project and open it again to try once more")
                                   : tr("This is a copy of a project that %1 hosts, and Live Sync is turned off on this device. Turn it on in "
                                        "File > Options > Live Sync to work on it")
                                         .arg(host);
    m_offFollower->setReadOnly(true, why);
    QTimer::singleShot(0, this, [this, notStarted, host] { // (S-F06) said where the reasons show
        showStatusNote(notStarted ? tr("This shared project is read-only: Live Sync could not start. Close the project and open it again to try once more.")
                                  : tr("This copy is read-only: %1 hosts the project, and Live Sync is turned off on this device. Turn it on in "
                                       "File > Options > Live Sync to work on it.")
                                        .arg(host),
                       0);
    });
}

// 0.103.0 (item 212): a shared project is opened: Live Sync, when it is switched on and waits to be used, starts now. False: it waits
// on (the writer did not give the key store's password or the PIN), and no other program of this device runs the service.
bool MainWindow::liveSyncWakeFor(const QString &projectFile)
{
    if (!liveSyncShared(projectFile) || liveSyncRunning())
        return true;
    ui::programLiveSyncControl(); // (a project that opens before the window's own parts were made)
    livesync::LiveSyncControl &c = livesync::liveSyncControl();
    if (!c.waiting() || c.wake())
        return true;
    return collab::LocalServer::isServed(collab::LocalLink::serverName(ui::liveSyncDir()), 300);
}

bool MainWindow::liveSyncBegin(const QString &projectFile)
{
    const QString folder = QFileInfo(projectFile).absolutePath();
    collab::ServiceClient *client = nullptr;
    if (collab::Service *svc = liveSyncService()) {
        collab::net::MemLink::Pair pair = collab::net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
        svc->attachWindow(pair.a);
        client = new collab::ServiceClient(pair.b);
    } else {
        const QString name = collab::LocalLink::serverName(ui::liveSyncDir());
        if (!collab::LocalServer::isServed(name)) {
            // the first window that needs it starts the service, detached; it ends by itself when nobody needs it. Windows (audit
            // WINwincode-1) and, since 0.104.0 (item 232), Linux start the program file itself: from an AppImage the service then has
            // a mount of its own and never runs from the mount of the window that started it, which ends with that window
            QProcess::startDetached(launcher::startProgram(), {QStringLiteral("--live-sync-service")});
            QElapsedTimer t;
            t.start();
            while (!collab::LocalServer::isServed(name, 200) && t.elapsed() < 8000) {
                QEventLoop l;
                QTimer::singleShot(100, &l, &QEventLoop::quit);
                l.exec();
            }
        }
        auto *link = collab::LocalLink::connectTo(name);
        QElapsedTimer t;
        t.start();
        while (link->state() == collab::net::Link::State::Connecting && t.elapsed() < 3000) {
            QEventLoop l;
            QTimer::singleShot(10, &l, &QEventLoop::quit);
            l.exec();
        }
        if (link->state() != collab::net::Link::State::Ready) {
            delete link;
            QMessageBox::warning(const_cast<MainWindow *>(this), tr("Open Project"),
                                 tr("This project is shared with Live Sync, but the Live Sync service of this device did not start. "
                                    "The project was not opened, so that nothing is changed outside Live Sync."));
            return false;
        }
        client = new collab::ServiceClient(link);
    }
    const collab::ServiceClient::Attached a = client->attach(folder, ui::liveSyncKeepHosting());
    if (!a.ok) {
        delete client;
        const QString why = tr("Live Sync cannot take this project now: %1").arg(a.text.isEmpty() ? a.code : a.text);
        if (a.code == QLatin1String("NOT_SHARED"))
            QMessageBox::warning(this, tr("Open Project"), tr("This folder is no longer shared by Live Sync on this device."));
        else
            cannotOpen(folder, why); // (of a copy: with the way out, 0.115.0)
        return false;
    }
    m_liveSync = new LiveSyncGlue(this, client);
    return true;
}

// Without "Keep hosting when the last window is closed", closing the last window of a project this device hosts ends the hosting. 0.115.0: a Quillbinder server that
// is connected and has everything takes the hosting over before, without a question. Without one, or when it does not come about, the writer is asked first while
// other devices are online.
bool MainWindow::liveSyncConfirmClose()
{
    collab::Service *svc = liveSyncService();
    if (!svc || !svc->isRunning() || svc->keepHosting())
        return true;
    if (m_handingToServer) // (closed once more while the server takes over)
        return false;
    for (QWidget *w : QApplication::topLevelWidgets())
        if (w != this && qobject_cast<MainWindow *>(w) && w->isVisible())
            return true; // another window of this program goes on
    QString server;
    if (!liveSyncHandToServer(&server))
        return false;
    if (!m_liveSync || !m_project || !svc->isRunning())
        return true;
    const QString uuid = m_liveSync->client()->uuid();
    if (!svc->isHosting(uuid))
        return true;
    int others = 0;
    for (const collab::ParticipantStatus &p : svc->statusModel()->project(uuid).participants)
        others += !p.thisDevice && p.online;
    if (others == 0)
        return true;
    QString text = tr("%n other device(s) (is|are) working on \"%1\" through this device. Closing the last window stops the hosting here: a connected "
                      "device that may host takes over after about 30 seconds, and until then the project cannot be changed. Turn on "
                      "\"Keep hosting when the last window is closed\" in File > Options > Live Sync to go on hosting.",
                      nullptr, others)
                       .arg(m_project->title());
    if (!server.isEmpty())
        text = tr("The server \"%1\" did not take over the hosting of this project now. Nothing is lost.").arg(server) + QStringLiteral("\n\n") + text;
    return livesync::confirmAction(this, tr("Close and Stop Hosting"), text, tr("Close"));
}

// The projects this program hosts go to the servers that can take them over at once. False: the writer canceled, the window stays. `notTaken`: the name of the server
// that did not take over the project of this window ("" = it did, or there is none).
bool MainWindow::liveSyncHandToServer(QString *notTaken)
{
    collab::Service *svc = liveSyncService();
    QStringList projects = collab::HandToServer::projects(*svc);
    const QString own = m_liveSync && m_project ? m_liveSync->client()->uuid() : QString();
    // first everything of this window goes to the service: what the server takes over is what the writer sees
    if (projects.contains(own)) {
        collab::HandToServer::serverFor(*svc, own, notTaken, false);
        QString err;
        bool saved = mindmaps::saveAll(m_project.get(), &err) && m_project->save(&err);
        for (int round = 0; saved && round < 10; ++round) {
            saved = m_liveSync->handOver(&err);
            if (!saved || !m_project->hasUnsavedChanges())
                break;
            saved = m_project->save(&err);
        }
        if (!saved) { // (closing says why, and asks)
            projects.removeAll(own);
            notTaken->clear();
        }
    }
    if (projects.isEmpty() || !svc->isRunning())
        return true;
    const QScopedValueRollback<bool> once(m_handingToServer, true);
    collab::HandToServer hand(svc);
    QEventLoop loop;
    connect(&hand, &collab::HandToServer::finished, &loop, &QEventLoop::quit);
    hand.start(projects);
    // (it takes a moment as a rule: the window that says so comes only when it takes longer)
    QTimer::singleShot(700, &loop, &QEventLoop::quit);
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    bool canceled = false;
    if (hand.isRunning()) {
        QProgressDialog wait(QString(), tr("Cancel"), 0, 0, this);
        // (a line of its own does not wrap: in German it was wider than an upright tablet)
        auto *text = new QLabel(tr("The server \"%1\" takes over the hosting, so that your other devices can go on. The program closes then.").arg(hand.serverName()));
        text->setWordWrap(true);
        text->setAlignment(Qt::AlignCenter);
        text->setMinimumWidth(text->fontMetrics().averageCharWidth() * 50);
        wait.setLabel(text);
        wait.setObjectName(QStringLiteral("handToServerWait"));
        wait.setWindowTitle(tr("Close"));
        if (auto *b = wait.findChild<QPushButton *>())
            b->setObjectName(QStringLiteral("handToServerCancel"));
        wait.setWindowModality(Qt::ApplicationModal);
        wait.setAutoClose(false);
        wait.setAutoReset(false);
        connect(&wait, &QProgressDialog::canceled, &loop, [&] {
            canceled = true;
            hand.stop();
            loop.quit();
        });
        wait.show();
        loop.exec();
    }
    if (hand.handed().contains(own))
        notTaken->clear();
    return !canceled;
}

void MainWindow::liveSyncAdopted()
{
    if (m_liveSyncUi)
        m_liveSyncUi->setProject(m_project.get());
    if (m_liveSync && m_project)
        m_liveSync->begin(m_project.get());
    liveSyncNetIcons();
    // 0.111.0: the fonts of a shared project, or of one that brings some along (openProject made most of them known already)
    const QStringList left = std::exchange(m_fontsLeft, {});
    if (m_project && (m_liveSync || QFileInfo(m_project->folderPath() + QLatin1Char('/') + fontfile::folderName()).isDir())) {
        m_projectFonts = new ProjectFonts(m_project.get(), m_liveSync ? m_liveSync->client() : nullptr, this);
        connect(m_projectFonts, &ProjectFonts::note, this, [this](const QString &t, int ms) { showStatusNote(t, ms); });
        if (m_liveSyncUi)
            m_liveSyncUi->setFonts(m_projectFonts);
        m_projectFonts->start(left);
    }
    // 0.111.0: what was changed on two devices, also when the project is not shared any more
    if (m_project && (m_liveSync || QFileInfo(m_project->folderPath() + QStringLiteral("/conflicts")).isDir())) {
        m_projectQuestions = new ProjectQuestions(m_project.get(), m_liveSync ? m_liveSync->client() : nullptr, this);
        connect(m_projectQuestions, &ProjectQuestions::note, this, [this](const QString &t, int ms) { showStatusNote(t, ms); });
        connect(m_projectQuestions, &ProjectQuestions::mergeWanted, this, &MainWindow::mergeQuestion);
        connect(m_projectQuestions, &ProjectQuestions::showDocumentWanted, this, &MainWindow::toolShowDocument);
        if (m_liveSyncUi)
            m_liveSyncUi->setQuestions(m_projectQuestions);
    }
}

// 1.0 (card N4): the window's status icons: this program's Live Sync, or, for a window whose project is served by the service
// of another program process of this device, the service's W_NET messages
void MainWindow::liveSyncNetIcons()
{
    NetStatusIcons *n = m_liveSyncUi ? m_liveSyncUi->netIcons() : nullptr;
    if (!n)
        return;
    collab::ServiceClient *c = m_liveSync ? m_liveSync->client() : nullptr;
    if (c && !liveSyncService()) {
        n->setSource([c] { return livesync::netStateFromJson(c->netState()); });
        connect(c, &collab::ServiceClient::netChanged, n, &NetStatusIcons::refresh, Qt::UniqueConnection);
    } else {
        n->setSource(nullptr);
    }
    n->setProjectUuid(c ? c->uuid() : QString());
}

void MainWindow::liveSyncEnd() { liveSyncDetach(); }

// Live Sync lets go of this window's project: what was captured is handed over, the locks are given up. The result holds the
// window's connection and its follower, which the project still points at: it must live as long as the project does (item 176: it was
// deleted before, and what the closing project asked its follower read freed memory).
std::unique_ptr<QObject> MainWindow::liveSyncDetach()
{
    if (m_liveSyncUi) {
        m_liveSyncUi->setFonts(nullptr);
        m_liveSyncUi->setQuestions(nullptr);
        m_liveSyncUi->setProject(nullptr);
    }
    delete std::exchange(m_projectQuestions, nullptr);
    if (m_projectFonts) { // (before the connection goes)
        m_projectFonts->stop();
        delete m_projectFonts;
        m_projectFonts = nullptr;
    }
    if (NetStatusIcons *n = m_liveSyncUi ? m_liveSyncUi->netIcons() : nullptr) { // (the icons let go of the window's link to the service first)
        n->setSource(nullptr);
        n->setProjectUuid(QString());
    }
    if (!m_liveSync)
        return nullptr;
    m_liveSync->end();
    std::unique_ptr<QObject> live(m_liveSync);
    m_liveSync = nullptr;
    return live;
}

// ---------------------------------------------------------------- the glue

LiveSyncGlue::LiveSyncGlue(MainWindow *window, collab::ServiceClient *client) : QObject(window), m_window(window), m_client(client)
{
    client->setParent(this);
    m_release.setInterval(2000);
    connect(&m_release, &QTimer::timeout, this, &LiveSyncGlue::releaseUnused);
}

LiveSyncGlue::~LiveSyncGlue()
{
    if (!m_jobsFolder.isEmpty() && snapshots::remoteJobsFor(m_jobsFolder) == m_jobs.get())
        snapshots::setRemoteJobs(m_jobsFolder, nullptr);
}

namespace {
// The snapshots of a shared project are changed by its host: the window asks its service, which asks the host (or is the host).
class WindowJobs : public snapshots::RemoteJobs {
public:
    explicit WindowJobs(collab::ServiceClient *client) : m_c(client) {}
    bool take(const QString &docId, const QString &title, QString *error) override
    {
        return run({{"op", "take"}, {"doc", docId}, {"title", title}}, error);
    }
    bool setTitle(const QString &docId, const QString &file, const QString &title, QString *error) override
    {
        return run({{"op", "rename"}, {"doc", docId}, {"file", file}, {"title", title}}, error);
    }
    bool remove(const QString &docId, const QString &file, QString *error) override
    {
        return run({{"op", "delete"}, {"doc", docId}, {"file", file}}, error);
    }
    bool rollBack(const QString &docId, const QString &file, bool allowEmpty, QString *error) override
    {
        return run({{"op", "rollBack"}, {"doc", docId}, {"file", file}, {"allowEmpty", allowEmpty}}, error);
    }

private:
    bool run(const QJsonObject &body, QString *error)
    {
        QString code, text;
        if (m_c && m_c->snapshotJob(body, &code, &text))
            return true;
        if (error)
            *error = !text.isEmpty() ? text
                     : code == QLatin1String("TIMEOUT") || code == QLatin1String("LINK")
                         ? QCoreApplication::translate("qb::LiveSyncGlue", "The Live Sync service did not answer.")
                         : QCoreApplication::translate("qb::LiveSyncGlue", "The host refused the snapshot job (%1).").arg(code);
        return false;
    }
    QPointer<collab::ServiceClient> m_c;
};
} // namespace

QString LiveSyncGlue::titleOf(const QString &id) const
{
    BinderItem *it = m_project ? m_project->item(id) : nullptr;
    return it ? it->title : id;
}

QString LiveSyncGlue::whyReadOnly() const { return m_client->readOnly() ? m_client->readOnlyReason() : QString(); }

// the project is closed and opened again; `refused`: its writer kept it open. (0.111.0) While it is being closed already, or a question
// about that is open, this one waits.
static void openAnew(MainWindow *w, const QString &file, const std::function<void()> &refused = {})
{
    QTimer::singleShot(w->isClosingProject() ? 200 : 0, w, [w, file, refused] {
        if (!w->project() || w->project()->indexPath() != file)
            return;
        if (w->isClosingProject())
            openAnew(w, file, refused);
        else if (w->closeProject())
            w->openProject(file);
        else if (refused)
            refused();
    });
}

// why a document cannot be edited here now, in words
QString LiveSyncGlue::refusalText(const QString &holder, const QString &reason)
{
    if (!holder.isEmpty())
        return tr("it is being edited on %1").arg(holder);
    if (reason == QLatin1String("NO_SPACE") || reason == QLatin1String("STORAGE_FAILED"))
        return tr("the host cannot save at the moment (its drive is full or reported an error)");
    if (reason == QLatin1String("HOST_BUSY"))
        return tr("the host is busy; try again in a moment");
    return reason;
}

void LiveSyncGlue::begin(Project *project)
{
    m_project = project;
    // what the window's saves would write goes to the service
    m_client->follow();
    connect(m_client, &collab::ServiceClient::eventApplied, this,
            [this](qint64 seq, const QString &opId, const QString &actor, bool own, const QJsonArray &ops, const QStringList &paths, const QJsonObject &) {
                onEvent(seq, opId, actor, own, ops, paths);
            });
    connect(m_client, &collab::ServiceClient::stateChanged, this, &LiveSyncGlue::onState);
    connect(m_client, &collab::ServiceClient::lockGranted, this, [this](const QString &r) { onLockResult(r, true, QString()); });
    connect(m_client, &collab::ServiceClient::lockDenied, this, [this](const QString &r, const QString &holder, const QString &reason) {
        onLockResult(r, false, refusalText(holder, reason));
    });
    connect(m_client, &collab::ServiceClient::lockRevoked, this, [this](const QString &r, const QString &reason) {
        if (r.startsWith(QLatin1String("doc:"))) {
            // (0.110.0) taken over, or handed over: from now on the other device counts as writing (sinceOther)
            if (reason == QLatin1String("takeover") || reason == QLatin1String("handover"))
                m_takenAt.insert(r.mid(4), QDateTime::currentMSecsSinceEpoch());
            m_window->showStatusNote(tr("\"%1\" is now edited on another device. What you wrote there last is not lost: if you both changed the document, "
                                          "you are asked which version stays.").arg(titleOf(r.mid(4))), 8000);
            // what was typed and not yet saved is handed to the service now: without the lock the host refuses it, and it is brought
            // together with what the other device writes (0.111.0; before, it became a recovery draft); it is never written over that text
            QTimer::singleShot(0, this, [this] {
                if (m_project && !m_ended) {
                    QString err;
                    m_project->save(&err);
                }
            });
        }
    });
    connect(m_client, &collab::ServiceClient::replicaReplaced, this, [this] {
        // the folder was made again from the host's files: the window opens the project anew
        const QString file = m_project ? m_project->indexPath() : QString();
        if (file.isEmpty())
            return;
        openAnew(m_window, file, [w = m_window] { // (its changes are nowhere else yet: the writer kept it open)
            w->showStatusNote(LiveSyncGlue::tr("This project was brought up to date from the host. Close and open it to see the newest state."), 0);
        });
    });
    // (0.111.0) the service could not keep a change (mostly a full disk): the writer knows it, before it counted as saved
    connect(m_client, &collab::ServiceClient::refused, this, [this](const QString &reason) {
        m_window->showStatusNote(tr("Your last changes are not saved: Live Sync cannot write on this device (%1). They are kept in this window and "
                                    "tried again every few seconds. Make room on the disk before you close the project.")
                                     .arg(reason),
                                 0);
        m_refusedNote = true;
    });
    connect(m_client, &collab::ServiceClient::takenAgain, this, [this] {
        if (!std::exchange(m_refusedNote, false))
            return;
        m_window->clearStatusNote();
        m_window->showStatusNote(tr("Live Sync could write again: your changes are saved on this device."), 8000);
    });
    connect(m_client, &collab::ServiceClient::sharingEnded, this, [this] {
        // (0.100.0, S-F05) the sharing ended: the lock gate would ask a service that no longer knows the project, so the window
        // opens it again as a project of its own at once
        m_client->follower()->setMine({});
        if (!m_project || m_project->indexPath().isEmpty())
            return;
        m_sharingOver = true;
        QString why;
        if (keepAsOwn(&why))
            return;
        m_window->showStatusNote(tr("Your last changes are not saved: Live Sync cannot write on this device (%1). They are kept in this window and "
                                    "tried again every few seconds. Make room on the disk before you close the project.")
                                     .arg(why),
                                 0);
        m_refusedNote = true;
        auto *again = new QTimer(this);
        connect(again, &QTimer::timeout, this, [this, again] {
            if (!m_sharingOver || m_ended || keepAsOwn(nullptr))
                again->deleteLater();
        });
        again->start(5000);
    });
    connect(m_client, &collab::ServiceClient::notRemoved, this, [this](const QStringList &items) {
        const QStringList titles = m_project && !m_ended ? collab::takeBack(m_project, m_client, items) : QStringList();
        if (titles.isEmpty())
            return;
        m_window->showStatusNote(titles.size() == 1 ? tr("\"%1\" stays where it was: it is being written in on another device, or was changed there just now.").arg(titles.first())
                                                    : tr("%n document(s) stay where they were: they are being written in on another device, or were changed there just now.", nullptr, int(titles.size())),
                                 10000);
        m_window->updateActions();
    });
    connect(m_client, &collab::ServiceClient::rejected, this, [this](const QString &, const QJsonArray &rejects) {
        QStringList what;
        for (const QJsonValue &v : rejects) {
            const QString unit = v.toObject().value(QStringLiteral("unit")).toString();
            if (story::Part part; story::Board::partOf(unit.section(QLatin1Char(':'), 1).section(QLatin1Char('_'), 0, 0), &part))
                what << story::Board::partName(part); // (0.116.0)
            else if (!unit.startsWith(QLatin1String("font:"))) // (0.111.0: a font that was not taken is no change of the writer's)
                what << unit;
        }
        if (what.isEmpty())
            return;
        m_window->showStatusNote(tr("Some changes were not accepted by the host and were kept as a draft: %1").arg(what.join(QStringLiteral(", "))), 10000);
    });
    connect(m_client, &collab::ServiceClient::serviceGone, this, [this] {
        m_window->showStatusNote(tr("The connection to the Live Sync service was lost. Your changes are kept on this device."), 0);
    });
    // 0.105.0 (item 250): Co-Op: the live stream of what this window writes, and of what the others write
    m_coop = new CoOpWindow(m_client, project, this);
    connect(m_client, &collab::ServiceClient::liveReceived, m_coop, &CoOpWindow::take);
    connect(m_coop, &CoOpWindow::reloadNow, this, &LiveSyncGlue::readLive);
    TextEditor::setLockGate(m_project, [this](const QString &docId, bool) {
        const QString resource = QStringLiteral("doc:") + docId;
        if (m_client->holds(resource))
            return true;
        if (m_wanted.contains(docId))
            return false; // asked already, the answer is on its way
        m_wanted.insert(docId);
        m_client->lock({resource});
        return false;
    });
    m_jobs = std::make_unique<WindowJobs>(m_client);
    m_jobsFolder = project->folderPath();
    snapshots::setRemoteJobs(m_jobsFolder, m_jobs.get());
    m_release.start();
    onState();
}

// LIVESYNC-2: the folder is this device's own now. What the window captured and did not send yet is written into it, and the gate is
// left, so that the final save of closeProject() writes the files itself (before, it was captured and sent to a service that had
// dropped the project: the typing since the last save was lost). 0.111.0: only once all of it is written (the drive may be full).
bool LiveSyncGlue::keepAsOwn(QString *why)
{
    const QString root = m_project->folderPath(), file = m_project->indexPath();
    QString first;
    const QList<collab::FileChange> unsent = m_client->unsent();
    m_project->setFollower(nullptr); // (else the gate takes these files, too)
    for (const collab::FileChange &c : unsent) {
        const QString path = root + QLatin1Char('/') + c.path;
        QString err;
        if (c.kind == collab::FileChange::Put) {
            QDir().mkpath(QFileInfo(path).absolutePath());
            if (!safesave::writeFile(path, c.data, &err) && first.isEmpty())
                first = err;
        } else if (c.kind == collab::FileChange::Remove) {
            QFile::remove(path);
        } else {
            qb::pathsafety::removeTree(path);
        }
    }
    if (!first.isEmpty()) {
        m_project->setFollower(m_client->follower());
        if (why)
            *why = first;
        return false;
    }
    m_sharingOver = false;
    m_client->stopFollowing();
    m_client->forgetUnsent();
    if (std::exchange(m_refusedNote, false))
        m_window->clearStatusNote();
    openAnew(m_window, file);
    return true;
}

void LiveSyncGlue::end()
{
    if (m_ended)
        return;
    m_ended = true;
    m_release.stop();
    if (m_coop)
        m_coop->stop();
    if (!m_jobsFolder.isEmpty() && snapshots::remoteJobsFor(m_jobsFolder) == m_jobs.get())
        snapshots::setRemoteJobs(m_jobsFolder, nullptr);
    // (0.111.0: nothing can be typed any more while the last changes are on their way: it would be saved nowhere)
    TextEditor::setLockGate(m_project, [](const QString &, bool) { return false; });
    m_client->stopFollowing();
    m_client->follower()->capture().flush(); // (0.111.0: also a file that was written alone since the last save)
    // what was captured is handed over, then every lock is given up once the host confirmed
    if (m_project)
        m_client->sendCaptured();
    m_client->flush(5000);
    if (!m_client->follower()->mine().isEmpty()) {
        m_client->unlock(m_client->follower()->mine());
        // the service gives them up once the host confirmed the flush; the window leaves after it told so
        QElapsedTimer t;
        t.start();
        while (!m_client->follower()->mine().isEmpty() && t.elapsed() < 5000 && m_client->linkAlive()) {
            QEventLoop l;
            QTimer::singleShot(10, &l, &QEventLoop::quit);
            l.exec();
        }
    }
    TextEditor::setLockGate(m_project, TextEditor::LockGate());
    m_client->detach();
}

bool LiveSyncGlue::lockAndWait(const QString &docId, QString *why, int timeoutMs)
{
    const QString resource = QStringLiteral("doc:") + docId;
    if (m_client->holds(resource))
        return true;
    bool answered = false, granted = false;
    QString text;
    auto c1 = connect(m_client, &collab::ServiceClient::lockGranted, this, [&](const QString &r) {
        if (r == resource) {
            answered = granted = true;
        }
    });
    auto c2 = connect(m_client, &collab::ServiceClient::lockDenied, this, [&](const QString &r, const QString &holder, const QString &reason) {
        if (r == resource) {
            answered = true;
            text = refusalText(holder, reason);
        }
    });
    m_client->lock({resource});
    QElapsedTimer t;
    t.start();
    while (!answered && t.elapsed() < timeoutMs && m_client->linkAlive()) {
        QEventLoop l;
        QTimer::singleShot(10, &l, &QEventLoop::quit);
        l.exec();
    }
    disconnect(c1);
    disconnect(c2);
    if (!granted && why)
        *why = text.isEmpty() ? tr("the lock was not granted in time") : text;
    return granted;
}

// 0.105.0 (item 250): a document whose commit came while it was written live is read now, as onEvent reads a commit
void LiveSyncGlue::readLive(const QString &docId)
{
    Project *p = m_project.data();
    if (!p || m_ended || !p->item(docId))
        return;
    collab::WindowScope window;
    collab::Capture &cap = m_client->follower()->capture();
    cap.setSuspended(true);
    p->beginRemoteApply();
    p->docs()->reload(docId);
    p->docs()->recount(docId);
    p->endRemoteApply();
    cap.setSuspended(false);
    if (m_coop)
        m_coop->readAgain(docId);
}

void LiveSyncGlue::onState()
{
    const int st = m_client->stateCode();
    if (st != m_lastState) {
        m_lastState = st;
        if (st == int(collab::ShareState::NotConnected)) {
            m_window->showStatusNote(tr("Not connected. Your changes are kept on this device."), 0);
            m_offlineNote = true;
        } else if (m_offlineNote) {
            // the connection is back: the note that stayed (no time limit) goes
            m_offlineNote = false;
            m_window->clearStatusNote();
        }
    }
    TextEditor::refreshLiveReadOnly(m_project); // (0.100.0, S-F06) the Reader role comes and goes
    if (m_window->m_inspector)
        m_window->m_inspector->refreshLiveReadOnly(); // ... and the synopsis, the title and the comment cards with it
    for (EditorPane *pane : m_window->m_panes)
        if (pane) {
            pane->refreshHeader();
            if (pane->corkboard())
                pane->corkboard()->refreshLiveReadOnly();
            if (pane->outliner())
                pane->outliner()->refreshLiveReadOnly();
        }
    m_window->updateActions();
}

// 0.110.0 (S-F02 on the tablets, once in six complete runs): keys typed on a device after another one had taken the document over
// waited, and the document was asked for again and again, because the new writer had not written yet and so counted as quiet. When the
// new writer paused for 5 s and gave the token up, the asking window could get the document back by itself: the waiting keys went into
// the text, and the first keys of the one who had taken over were refused. A takeover counts as the other writer's move.
qint64 LiveSyncGlue::sinceOther(const QString &docId) const
{
    const qint64 moved = m_coop ? m_coop->sinceMoved(docId) : -1;
    const auto taken = m_takenAt.constFind(docId);
    if (taken == m_takenAt.constEnd())
        return moved;
    const qint64 since = QDateTime::currentMSecsSinceEpoch() - *taken;
    return moved < 0 ? since : qMin(moved, since);
}

void LiveSyncGlue::onLockResult(const QString &resource, bool granted, const QString &text)
{
    if (!resource.startsWith(QLatin1String("doc:")))
        return;
    const QString id = resource.mid(4);
    m_wanted.remove(id);
    // 0.106.2 (found by S-F12 over the internet): a watcher who starts typing just as the Co-Op writer gives the token up was refused
    // and lost the first letters. While the editor holds keys and the other writer has been quiet for 4 s, a refusal is asked again
    // for up to 8 s; the keys wait meanwhile. Keys typed while the other writes are let go at once (S-F11: they came in later)
    if (!granted && !m_ended && TextEditor::holdsKeys(m_project, id)) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const qint64 since = m_askingSince.value(id, now);
        m_askingSince.insert(id, since);
        if (collab::coop::askAgain(sinceOther(id), now - since)) {
            QTimer::singleShot(400, this, [this, id, text] {
                if (m_ended || !m_project || !TextEditor::holdsKeys(m_project, id) || m_wanted.contains(id))
                    return;
                const QString res = QStringLiteral("doc:") + id;
                if (m_client->holds(res)) {
                    onLockResult(res, true, QString());
                    return;
                }
                if (!collab::coop::askAgain(sinceOther(id), 0)) {
                    onLockResult(res, false, text); // (the other writes again: the refusal stands)
                    return;
                }
                m_wanted.insert(id);
                m_client->lock({res});
            });
            return;
        }
    }
    m_askingSince.remove(id);
    if (granted)
        m_takenAt.remove(id);
    if (granted && m_coop)
        m_coop->lockGranted(id); // (before the editor types the keys it held: Co-Op follows them from the first)
    TextEditor::lockResult(m_project, id, granted);
    if (!granted)
        m_window->showStatusNote(tr("\"%1\" cannot be edited here now: %2").arg(titleOf(id), text.isEmpty() ? tr("the lock was refused") : text), 8000);
}

void LiveSyncGlue::releaseUnused()
{
    if (m_ended || !m_project || m_client->busy())
        return;
    QStringList give;
    for (const QString &r : m_client->follower()->mine()) {
        if (r.startsWith(QLatin1String("doc:")) && !TextEditor::shown(m_project, r.mid(4)))
            give << r;
    }
    if (!give.isEmpty())
        m_client->unlock(give);
}

// A commit of another device (or the host's derived data of this one) is in the folder: the open project takes it in (collab/TakeIn.h).
void LiveSyncGlue::onEvent(qint64, const QString &, const QString &, bool own, const QJsonArray &opsJson, const QStringList &paths)
{
    Project *p = m_project.data();
    if (!p || m_ended)
        return;
    collab::TakeInHooks hooks;
    hooks.putOff = [this](const QString &id) { return m_coop && m_coop->deferReload(id); };
    hooks.readAgain = [this](const QString &id) {
        if (m_coop)
            m_coop->readAgain(id);
    };
    hooks.saveMindMap = [p](const QString &id) {
        if (MindMapDoc *board = mindmaps::openDoc(p, id))
            board->saveForOther();
    };
    hooks.readMindMap = [p](const QString &id) {
        if (MindMapDoc *board = mindmaps::openDoc(p, id))
            board->readAgain();
    };
    const collab::TakenIn taken = collab::takeIn(p, m_client, own, opsJson, paths, hooks);
    if (!taken.problem.isEmpty())
        m_window->showStatusNote(tr("A change from another device could not be taken in; close and open the project again. (%1)").arg(taken.problem), 0);
    if (story::Board *board = story::Board::existing(p)) { // 0.116.0: plot notes, dates, who appears where
        QStringList mine = paths;
        mine.removeIf([&](const QString &path) { return !own || taken.toolFiles.contains(path); });
        board->readAgain(mine, true);
        board->readAgain(taken.toolFiles);
    }
    // 0.116.0: marks of the revision pass are in the folder: made, changed or removed on another device, or this window's own (that has to be known,
    // too: until then the folder shows what was before)
    QStringList marks;
    for (const QString &path : paths)
        if (path.startsWith(QLatin1String("tooldata/revision/")))
            marks << path.section(QLatin1Char('/'), -1);
    if (!marks.isEmpty() && p->revisionMarksLoaded())
        p->revisionMarks()->readAgain(marks);
    else if (!marks.isEmpty())
        m_window->revisionProjectOpened();
    for (const QString &tool : taken.tools)
        QTimer::singleShot(0, &toolhost::host(), [tool] { toolhost::host().notifyProjectDataChanged(tool); });
    if (m_window->m_projectFonts)
        m_window->m_projectFonts->applied(paths, own); // 0.111.0: a font arrived, or the texts name other ones
    if (m_window->m_projectQuestions)
        m_window->m_projectQuestions->applied(paths);
    m_window->updateActions();
}

} // namespace qb

namespace qb {
namespace ui {

// the program's control of Live Sync: made once, with a service of its own that starts when Live Sync is on in the settings
livesync::LiveSyncControl *programLiveSyncControl()
{
    static livesync::ServiceControl *control = nullptr;
    if (!control && !livesync::hasLiveSyncControl()) {
        control = new livesync::ServiceControl(nullptr, qApp);
        livesync::setLiveSyncControl(control);
        crypto::KeyStore::setWaitHandler(waitForKeyStore); // (as long as the writer needs for it)
        // 0.99.0 (AU-16): the wallet's passphrase question works before the service starts (it needs the device's key)
        livesync::installWalletDialogs();
        // 1.0 (card N3): a connection over the internet without a direct path: the help window (once a minute per device at most)
        QObject::connect(control, &livesync::LiveSyncControl::wanNoDirectPath, qApp, [](const QString &device) {
            if (!QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                livesync::showWanHelp(QApplication::activeWindow(), device);
        });
        control->startIfEnabled(); // (0.103.0: it starts when it is used)
    }
    return control;
}

} // namespace ui

void MainWindow::liveSyncInstallUi()
{
    if (m_liveSyncUi)
        return;
    ui::programLiveSyncControl();
    m_liveSyncService = ui::inProcessLiveSyncService();
    m_liveSyncUi = new livesync::LiveSyncUi(this);
    m_liveSyncUi->attachFooter(m_binder, m_panes[0]);
    m_liveSyncUi->installInspectorTab(m_inspector);
    m_liveSyncUi->attachBinder(m_binder);
    if (auto *lay = qobject_cast<QVBoxLayout *>(m_editorArea->layout()))
        lay->insertWidget(1, m_liveSyncUi->bars());
    connect(m_liveSyncUi, &livesync::LiveSyncUi::openProjectRequested, this, [this](const QString &folder) {
        const QString file = Project::resolveProjectFile(folder);
        openProject(file.isEmpty() ? folder : file);
    });
    // a project shared from this window is opened again as a follower of the service (closing saves it first)
    connect(&livesync::liveSyncControl(), &livesync::LiveSyncControl::accessChanged, this, [this] {
        QTimer::singleShot(0, this, [this] {
            if (!m_project || m_liveSync || m_project->isFollower())
                return;
            const QString file = Project::resolveProjectFile(m_project->folderPath());
            if (m_liveSyncReopening || file.isEmpty() || !liveSyncShared(file))
                return;
            m_liveSyncReopening = true; // (opening spins the event loop: another signal must not start a second reopening)
            if (closeProject())
                openProject(file);
            m_liveSyncReopening = false;
        });
    });
    // 0.103.1 (item 222): a hosted project opened while Live Sync was off is closed (and saved) before the service starts, and opened
    // again as a follower once it runs: the service and the window must never both write to its folder
    connect(&livesync::liveSyncControl(), &livesync::LiveSyncControl::aboutToStart, this, [this] {
        if (!m_project || !m_hostedOffline || m_liveSync || m_project->isFollower() || m_liveSyncReopening)
            return;
        const QString file = Project::resolveProjectFile(m_project->folderPath());
        m_liveSyncReopening = true;
        if (closeProject())
            m_reopenAfterStart = file;
        m_liveSyncReopening = false;
    }, Qt::DirectConnection);
    // rc8 (item 274, found by the system test S-F13): Live Sync switched off while this window holds a project of the service (a
    // follower): before, the window kept the follower of a service that had stopped, so what was typed then reached no folder.
    // Now it closes the project while the service still runs (what was typed is handed over) and opens it again once the service
    // has stopped: a project this device hosts as any project (item 222), a copy read-only with its note.
    connect(&livesync::liveSyncControl(), &livesync::LiveSyncControl::aboutToStop, this, [this] {
        if (!m_project || !m_liveSync || !m_project->isFollower() || m_liveSyncReopening)
            return;
        const QString file = Project::resolveProjectFile(m_project->folderPath());
        m_liveSyncReopening = true;
        if (closeProject())
            m_reopenAfterStart = file;
        m_liveSyncReopening = false;
    }, Qt::DirectConnection);
    connect(&livesync::liveSyncControl(), &livesync::LiveSyncControl::enabledChanged, this, [this] {
        if (m_reopenAfterStart.isEmpty())
            return;
        const QString file = m_reopenAfterStart;
        m_reopenAfterStart.clear();
        QTimer::singleShot(0, this, [this, file] {
            if (!m_project && !file.isEmpty())
                openProject(file);
        });
    });
    connect(&livesync::liveSyncControl(), &livesync::LiveSyncControl::draftActionRequested, this,
            [this](livesync::DraftAction *action) { liveSyncDraftAction(action); }, Qt::DirectConnection);
    if (m_project)
        m_liveSyncUi->setProject(m_project.get());
    if (m_projectFonts) // (a project opened before this, from the command line for example)
        m_liveSyncUi->setFonts(m_projectFonts);
    if (m_projectQuestions)
        m_liveSyncUi->setQuestions(m_projectQuestions);
    liveSyncNetIcons();
}

// A recovery draft's text goes into the project from this window: compared with the document (the Compare view), kept as a new
// document beside it, or taken over (the document's lock, a snapshot of its present text first, then the draft's text as a change).
// The draft itself stays in the list until the writer deletes it.
void MainWindow::liveSyncDraftAction(livesync::DraftAction *a)
{
    if (!a || a->handled || !m_project || !m_liveSync || !m_project->isFollower() || m_liveSync->client()->uuid() != a->uuid)
        return;
    a->handled = true;
    livesync::LiveSyncControl &control = livesync::liveSyncControl();
    BinderItem *item = m_project->item(a->docId);
    const bool there = item && item->hasText();
    // (0.111.0) the snapshots that one of two hosts had made: each becomes a document (a snapshot is made by the host alone)
    if (a->what == livesync::DraftInfo::Snapshots) {
        if (a->kind != livesync::DraftAction::KeepAsCopy)
            return;
        BinderItem *folder = there && item->parent ? item->parent : m_project->draft();
        int row = there && item->parent ? item->row() + 1 : -1, made = 0;
        for (const auto &f : std::as_const(a->files)) {
            const QString name = QFileInfo(f.first).completeBaseName();
            const bool rtf = f.first.endsWith(QLatin1String(".rtf"));
            if (!rtf && !f.first.endsWith(QLatin1String(".md")))
                continue; // (the list of their titles)
            const QDateTime when = QDateTime::fromString(name, QStringLiteral("yyyyMMdd-HHmmss"));
            BinderItem *copy = m_project->model()->createItem(folder, row, ItemType::Text,
                                                              tr("%1 (snapshot of %2)").arg(a->title, when.isValid() ? QLocale().toString(when, QLocale::ShortFormat) : name));
            if (!copy)
                continue;
            QTextDocument text;
            m_project->docs()->deserialize(copy->id, f.second, &text, rtf);
            QTextCursor(m_project->docs()->text(copy->id)).insertFragment(QTextDocumentFragment(&text));
            row = row < 0 ? row : row + 1;
            ++made;
        }
        QString err;
        if (made == 0 || !m_project->save(&err))
            emit control.draftNote(made == 0 ? tr("The copy could not be made.") : tr("The copy could not be saved: %1").arg(err));
        else
            emit control.draftNote(tr("%n snapshot(s) are kept as new documents.", nullptr, made));
        return;
    }
    // (0.111.0) what is no text of a document of the project: a mind map, an object, an entry of the binder, a text whose document is gone
    if (a->what == livesync::DraftInfo::Other || (!there && a->kind == livesync::DraftAction::TakeOver)) {
        if (a->kind != livesync::DraftAction::TakeOver)
            return;
        QString why;
        if (collab::putBack(m_project.get(), m_liveSync->client(), a->ops, a->files, a->title, &why))
            emit control.draftNote(tr("What the draft held is in the project now. The draft stays in the list."));
        else
            emit control.draftNote(tr("The draft could not be taken over: %1.").arg(why));
        return;
    }
    if (!there && a->kind == livesync::DraftAction::Compare) {
        emit control.draftNote(tr("The document of this draft is not in the project any more. Keep the draft as a copy to read it."));
        return;
    }
    // (0.111.0) what else belongs to the draft's text: its pictures and media, and its notes
    const auto putRest = [this, a](const QString &id, bool notes) {
        QList<QPair<QString, QByteArray>> rest;
        for (const auto &f : std::as_const(a->files)) {
            const collab::PathInfo info = collab::classify(f.first);
            if (info.id == a->docId && info.kind != collab::PathKind::Text && (notes || info.kind != collab::PathKind::Notes))
                rest << qMakePair(QStringLiteral("content/") + id + f.first.mid(int(8 + a->docId.size())), f.second);
        }
        m_liveSync->client()->putFiles(rest);
    };
    QTextDocument draft;
    m_project->docs()->deserialize(a->docId, a->text, &draft, a->rtf);
    if (a->kind == livesync::DraftAction::KeepAsCopy) {
        BinderItem *parent = there && item->parent ? item->parent : m_project->draft();
        BinderItem *copy = m_project->model()->createItem(parent, there && item->parent ? item->row() + 1 : -1, ItemType::Text,
                                                          tr("%1 (draft)").arg(a->title.isEmpty() && item ? item->title : a->title));
        if (!copy) {
            emit control.draftNote(tr("The copy could not be made."));
            return;
        }
        QTextCursor c(m_project->docs()->text(copy->id));
        c.insertFragment(QTextDocumentFragment(&draft));
        QString err;
        if (!m_project->save(&err)) {
            emit control.draftNote(tr("The copy could not be saved: %1").arg(err));
            return;
        }
        putRest(copy->id, true); // (0.111.0: its notes and pictures, too)
        emit control.draftNote(tr("The draft is kept as the new document \"%1\".").arg(copy->title));
        return;
    }
    if (a->kind == livesync::DraftAction::Compare) {
        // the draft's text is taken into the document only with its lock (the compare window changes the document itself)
        QString why;
        if (!m_liveSync->lockAndWait(a->docId, &why))
            emit control.draftNote(tr("The draft is shown for reading only: \"%1\" cannot be changed here now (%2).").arg(item->title, why));
        compareWithText(item, &draft, tr("Recovery draft of \"%1\"").arg(item->title));
        return;
    }
    // Take Over
    QString why;
    if (!m_liveSync->lockAndWait(a->docId, &why)) {
        emit control.draftNote(tr("\"%1\" cannot be taken over now: %2.").arg(item->title, why));
        return;
    }
    QString err;
    if (!snapshots::take(m_project.get(), a->docId, tr("Before taking over a recovery draft"), &err)) {
        emit control.draftNote(tr("Nothing was changed: the snapshot of the present text could not be made (%1).").arg(err));
        return;
    }
    // (0.100.0, S-F08) the text this window shows is what the host holds now. After the lock was lost, this window's text stayed what it
    // had typed (it was handed over and kept as a draft), because a text that was edited here is never read anew while its undo steps
    // are there; the files moved on to the other device's text. The window compares its new text with what it read last, so the draft's
    // text, equal to the stale one, was taken for "no change" and nothing reached the host. What was handed over is not unsaved any
    // more: the steps are dropped and the text is read again.
    {
        QTextDocument *shown = m_project->docs()->text(a->docId);
        shown->setModified(false);
        shown->clearUndoRedoStacks();
        m_project->docs()->reload(a->docId);
    }
    QTextCursor c(m_project->docs()->text(a->docId));
    c.beginEditBlock();
    c.select(QTextCursor::Document);
    c.removeSelectedText();
    c.insertFragment(QTextDocumentFragment(&draft));
    c.endEditBlock();
    const bool savedOk = m_project->save(&err);
    if (!savedOk) {
        emit control.draftNote(tr("The draft's text could not be saved: %1").arg(err));
        return;
    }
    putRest(a->docId, false);
    QString note = tr("The draft's text is now the text of \"%1\"; a snapshot of the text before is kept. The draft stays in the list.").arg(item->title);
    if (std::any_of(a->files.cbegin(), a->files.cend(), [](const auto &f) { return collab::classify(f.first).kind == collab::PathKind::Notes; }))
        note += QLatin1Char(' ') + tr("It also has notes: Keep as Copy brings them into the project.");
    emit control.draftNote(note);
}

void MainWindow::compareWithText(BinderItem *item, QTextDocument *other, const QString &name)
{
    CompareDialog dlg(m_project.get(), compare::compareVersions(m_project.get(), item->id, other, name), this);
    dlg.exec();
}

void MainWindow::mergeQuestion(const QString &question)
{
    collab::Conflict q;
    BinderItem *item = m_projectQuestions && m_projectQuestions->find(question, &q) ? m_project->item(q.doc) : nullptr;
    if (!item || !item->hasText())
        return;
    QTextDocument now, other;
    QString why;
    if (m_liveSync && !m_liveSync->lockAndWait(q.doc, &why)) {
        showStatusNote(tr("\"%1\" cannot be changed here now: %2.").arg(item->title, why), 0);
        return;
    }
    if (m_projectQuestions->texts(q, &now, &other))
        compareWithText(item, &other, tr("Kept version of \"%1\" (%2)").arg(item->title, m_projectQuestions->sideText(q.other)));
    else
        showStatusNote(tr("The kept version of \"%1\" cannot be read.").arg(item->title), 0);
}

void MainWindow::liveSyncSelected(const QString &docId)
{
    if (m_liveSyncUi)
        m_liveSyncUi->setSelectedDocument(docId);
}

} // namespace qb
