#include "ui/LiveSyncStatusWindow.h"

#include "core/Launcher.h"
#include "AppInfo.h"
#include "core/TestSwitches.h"
#include "core/collab/KeyAccess.h"
#include "core/collab/Service.h"
#include "core/collab/net/DeviceIdentity.h"
#include "ui/AccessAsk.h"
#include "ui/AppSettings.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/LiveSyncServiceControl.h"
#include "ui/LiveSyncWallet.h"

#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include <QHash>
#include <QLabel>
#include <QListWidget>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <cstdio>

namespace qb {
namespace ui {

LiveSyncStatusWindow::LiveSyncStatusWindow(collab::StatusModel *model, QWidget *parent) : QWidget(parent), m_model(model)
{
    setObjectName(QStringLiteral("liveSyncStatusWindow"));
    setWindowTitle(tr("Live Sync"));
    auto *lay = new QVBoxLayout(this);
    m_label = new QLabel(this);
    m_label->setObjectName(QStringLiteral("liveSyncStatusLabel"));
    m_label->setAccessibleName(tr("Hosted projects"));
    lay->addWidget(m_label);
    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("liveSyncStatusList"));
    m_list->setAccessibleName(tr("Projects hosted for other devices"));
    lay->addWidget(m_list);
    auto *open = new QPushButton(tr("Open Project"), this);
    open->setObjectName(QStringLiteral("liveSyncOpenProject"));
    connect(open, &QPushButton::clicked, this, [this] {
        const int row = m_list->currentRow();
        const QStringList folders = hostedFolders();
        if (row >= 0 && row < folders.size())
            emit openProjectRequested(folders.at(row));
        else if (folders.size() == 1)
            emit openProjectRequested(folders.first());
    });
    lay->addWidget(open);
    auto *quit = new QPushButton(tr("Stop Hosting and Quit"), this);
    quit->setObjectName(QStringLiteral("liveSyncStopAndQuit"));
    connect(quit, &QPushButton::clicked, this, &LiveSyncStatusWindow::stopAndQuitRequested);
    lay->addWidget(quit);
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_tray = new QSystemTrayIcon(windowIcon(), this);
        m_tray->setToolTip(tr("Live Sync"));
        connect(m_tray, &QSystemTrayIcon::activated, this, [this] {
            show();
            raise();
        });
        m_tray->show();
    }
    connect(model, &collab::StatusModel::projectsChanged, this, &LiveSyncStatusWindow::refresh);
    connect(model, &collab::StatusModel::projectChanged, this, &LiveSyncStatusWindow::refresh);
    refresh();
}

int LiveSyncStatusWindow::hostedCount() const { return hostedFolders().size(); }

QStringList LiveSyncStatusWindow::hostedFolders() const
{
    QStringList l;
    for (const collab::ProjectStatus &p : m_model->projects())
        if (p.thisDeviceHosts())
            l << p.folder;
    return l;
}

QString LiveSyncStatusWindow::summary() const { return tr("Hosting %n project(s) for other devices", nullptr, hostedCount()); }

void LiveSyncStatusWindow::refresh()
{
    m_label->setText(summary());
    m_list->clear();
    for (const collab::ProjectStatus &p : m_model->projects())
        if (p.thisDeviceHosts()) {
            int others = 0;
            for (const collab::ParticipantStatus &x : p.participants)
                others += !x.thisDevice && x.online;
            m_list->addItem(tr("%1 (%n device(s) connected)", nullptr, others).arg(p.title));
        }
}

// ---------------------------------------------------------------- the service process

int runLiveSyncService(int argc, char **argv)
{
    QCoreApplication::setOrganizationName(QStringLiteral(QB_APP_NAME));
    QCoreApplication::setApplicationName(QStringLiteral(QB_APP_NAME));
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    // 0.99.0 (AU-15): with Live Sync turned off on this device nothing listens, announces or connects: the process ends at once (the
    // suites' switch keeps it running where a suite has no settings of its own)
    if (!livesync::prefEnabled() && !QB_TEST_ENV_SET("QB_LS_SWITCH_ON"))
        return 0;
    // 0.99.0 (AU-16): the process has windows, so it can ask for the wallet's passphrase and for the keys of encrypted projects
    livesync::installWalletDialogs();
    livesync::unlockSharedProjects(collab::net::DeviceIdentity::standardDir());
    collab::Service::Config cfg;
    cfg.quitWhenIdle = true;
    cfg.backupDir = [] { return AppSettings::instance().backupDir; }; // the backups of hosted projects go where the writer's program puts them
    cfg.backupKeep = [] { return AppSettings::instance().backupKeep; };
    // the suites' switches (test builds only): a port of their own, a short wait before the service ends
    int idleMs = 10000;
    if (QB_TEST_ENV_SET("QB_LS_PORT"))
        cfg.port = quint16(QB_TEST_ENV("QB_LS_PORT").toUInt());
    if (QB_TEST_ENV_SET("QB_LS_IDLE_MS"))
        idleMs = QB_TEST_ENV("QB_LS_IDLE_MS").toInt();
    if (QB_TEST_ENV_SET("QB_LS_NO_DISCOVERY"))
        cfg.discovery = false;
    cfg.idleMs = idleMs;
    collab::Service service(cfg);
    service.setKeepHosting(livesync::prefKeepHosting() || QB_TEST_ENV("QB_LS_KEEP_HOSTING") == QLatin1String("1")); // the writer's choice, as the program that handed hosting over had it
    if (QB_TEST_ENV_SET("QB_LS_PEERS")) // "<device id>=<address>:<port>;..." where discovery is off (the suites)
        for (const QString &part : QB_TEST_ENV("QB_LS_PEERS").split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            const QString id = part.section(QLatin1Char('='), 0, 0), where = part.section(QLatin1Char('='), 1);
            service.setPeerAddress(id, where.section(QLatin1Char(':'), 0, 0), quint16(where.section(QLatin1Char(':'), 1).toUInt()));
        }
    // 1.0 (card N3): over the internet as the program that handed hosting over had it (WAN on stays on here)
    if (livesync::prefWanOn()) {
        QString why;
        service.setWan(livesync::wanConfigFromSettings(true, &why));
    }
    QString error;
    if (!service.start(&error)) {
        // another service of this device is already running: nothing to do; any other reason is told
        if (!error.contains(QLatin1String("already")))
            std::fprintf(stderr, "Live Sync service: %s\n", qPrintable(error));
        return error.contains(QLatin1String("already")) ? 0 : 2;
    }
    QObject::connect(&service, &collab::Service::idle, &app, &QCoreApplication::quit);
    QObject::connect(&service, &collab::Service::quitRequested, &app, &QCoreApplication::quit);
    LiveSyncStatusWindow window(service.statusModel());
    QObject::connect(&window, &LiveSyncStatusWindow::stopAndQuitRequested, &app, &QCoreApplication::quit);
    QObject::connect(&window, &LiveSyncStatusWindow::openProjectRequested, &app, [](const QString &folder) {
        QProcess::startDetached(launcher::startProgram(), {folder});   // audit WINwincode-1
    });
    // 0.103.0 (item 214): a paired device asks to join while only this process runs: the question comes here
    QHash<QString, QPointer<livesync::AccessAskDialog>> asks;
    QObject::connect(&service, &collab::Service::accessAsked, &window, [&](const QString &device, const QString &name, const QString &uuid) {
        auto *d = new livesync::AccessAskDialog(name, uuid, service.projectsToOffer(device), [&service, device](const QString &u, livesync::AccessEntry::Role r) {
            service.answerAccessAsk(device, u, r == livesync::AccessEntry::Editor ? collab::Role::Editor
                                               : r == livesync::AccessEntry::Reader ? collab::Role::Reader
                                                                                    : collab::Role::None);
        }, nullptr, livesync::AccessAskKeys::of(service.keyAccess(), device));
        asks.insert(device, d);
        d->show();
        d->raise();
    });
    QObject::connect(&service, &collab::Service::accessAskEnded, &window, [&](const QString &device, bool) {
        if (livesync::AccessAskDialog *d = asks.value(device))
            d->over();
    });
    // 0.113.0: a device wants to open an encrypted project with a key of its own
    QHash<QString, QPointer<accessui::AskDialog>> keyAsks;
    QObject::connect(service.keyAccess(), &collab::KeyAccess::asked, &window, [&](const QString &uuid, const QString &device) {
        QPointer<accessui::AskDialog> &d = keyAsks[uuid + QLatin1Char('|') + device];
        if (!d || !d->isVisible())
            d = new accessui::AskDialog(service.keyAccess(), uuid, device);
        d->show();
        d->raise();
    });
    // 0.112.0: a server asks this device to open the locks of its encrypted projects
    QHash<QString, QPointer<livesync::VaultAskDialog>> vaultAsks;
    QObject::connect(&service, &collab::Service::vaultAsked, &window, [&](const QString &server, const QString &name, const QString &kind, const QString &needsKey) {
        livesync::LiveSyncControl::VaultQuestion ask{server, name, kind, needsKey, {}};
        for (const collab::Service::VaultQuestion &q : service.vaultQuestions()) // 0.115.0: what it is about
            if (q.server == server && q.kind == kind)
                ask.change = q.change;
        auto *d = new livesync::VaultAskDialog(ask, [&service, server, kind](bool allow) { service.answerVault(server, kind, allow); },
                                               &livesync::VaultAskDialog::askPassphrase);
        vaultAsks.insert(server + QLatin1Char('|') + kind, d);
        d->show();
        d->raise();
    });
    QObject::connect(&service, &collab::Service::vaultAskEnded, &window, [&](const QString &server, const QString &kind) {
        if (livesync::VaultAskDialog *d = vaultAsks.value(server + QLatin1Char('|') + kind))
            d->over();
    });
    // the window shows only while the service keeps hosting with no window of the program open
    QTimer show;
    show.setInterval(1000);
    QObject::connect(&show, &QTimer::timeout, &window, [&] {
        const bool want = service.keepHosting() && service.windowCount() == 0 && service.hostedCount() > 0;
        if (want != window.isVisible())
            window.setVisible(want);
    });
    show.start();
    return app.exec();
}

} // namespace ui
} // namespace qb
