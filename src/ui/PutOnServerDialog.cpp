#include "ui/PutOnServerDialog.h"

#include "core/crypto/ProjectCrypto.h"
#include "ui/HintLabel.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/SharedFolder.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace qb {
namespace livesync {

PutOnServerDialog::PutOnServerDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("putOnServerDialog"));
    setWindowTitle(tr("Put on the Server"));
    setModal(false);
    setAttribute(Qt::WA_DeleteOnClose);
    auto *v = new QVBoxLayout(this);
    m_intro = new QLabel(this);
    m_intro->setObjectName(QStringLiteral("putIntro"));
    m_intro->setTextFormat(Qt::PlainText);
    m_intro->setWordWrap(true);
    v->addWidget(m_intro);
    m_who = new QLabel(this);
    m_who->setObjectName(QStringLiteral("putWho"));
    m_who->setWordWrap(true);
    hintlabel::style(m_who);
    v->addWidget(m_who);
    auto *row = new QHBoxLayout;
    m_serverLabel = new QLabel(tr("Server:"), this);
    m_server = new QComboBox(this);
    m_server->setObjectName(QStringLiteral("putServer"));
    m_serverLabel->setBuddy(m_server);
    row->addWidget(m_serverLabel);
    row->addWidget(m_server, 1);
    v->addLayout(row);
    m_state = new QLabel(this);
    m_state->setObjectName(QStringLiteral("putState"));
    m_state->setWordWrap(true);
    m_state->setTextFormat(Qt::PlainText);
    v->addWidget(m_state);
    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("putProgress"));
    m_progress->setRange(0, 0); // (how much is copied is known on the server alone)
    m_progress->setTextVisible(false);
    v->addWidget(m_progress);
    v->addStretch(1);
    auto *buttons = new QHBoxLayout;
    m_put = new QPushButton(tr("Put on the Server"), this);
    m_put->setObjectName(QStringLiteral("putButton"));
    m_put->setDefault(true);
    m_close = new QPushButton(tr("Close"), this);
    m_close->setObjectName(QStringLiteral("putClose"));
    buttons->addStretch(1);
    buttons->addWidget(m_put);
    buttons->addWidget(m_close);
    v->addLayout(buttons);
    setMinimumWidth(460);

    LiveSyncControl &c = liveSyncControl();
    connect(m_put, &QPushButton::clicked, this, &PutOnServerDialog::begin);
    connect(m_close, &QPushButton::clicked, this, &QDialog::close);
    connect(m_server, &QComboBox::currentIndexChanged, this, [this] {
        m_result.clear();
        m_done = false;
        refresh();
    });
    connect(&c, &LiveSyncControl::putOnServerStep, this, [this] { refresh(); });
    connect(&c, &LiveSyncControl::putOnServerFinished, this, [this](bool ok, const QString &text) {
        m_done = ok;
        m_result = text;
        refresh();
    });
    connect(&c, &LiveSyncControl::enabledChanged, this, &PutOnServerDialog::refresh);
    connect(&c, &LiveSyncControl::discoveredChanged, this, &PutOnServerDialog::refresh); // (a device was paired or removed)
}

void PutOnServerDialog::setProject(const QString &folder, const QString &title)
{
    if (folder != m_folder) {
        m_result.clear();
        m_done = false;
    }
    m_folder = folder;
    m_title = title;
    m_intro->setText(tr("The server keeps \"%1\", makes its backups and hosts it from then on. You go on writing as before, and your other devices can open "
                        "the project even while this one is off.").arg(title));
    // (0.112.0; 0.113.0: a project with keys of its own)
    const crypto::ProjectSettings keys = crypto::settingsOf(folder);
    m_who->setText(keys.isEncryptedFolder() && !keys.keySet.isEmpty()
                       ? tr("The project stays encrypted on the server, which can read it only while its locks are open. Every device that has access to the project can open and "
                            "change it. When another device wants in, one of yours is asked.")
                   : keys.isEncryptedFolder()
                       ? tr("The project stays encrypted on the server, which can read it only while its locks are open. Every device that was let in on the server's page and "
                            "has your key can open and change the project.")
                       : tr("Every device that was let in on the server's page can open and change the project."));
    refresh();
}

QString PutOnServerDialog::serverId() const { return m_server->currentData().toString(); }

void PutOnServerDialog::refresh()
{
    LiveSyncControl &c = liveSyncControl();
    {
        const QString keep = serverId();
        const QSignalBlocker quiet(m_server);
        m_server->clear();
        for (const LiveSyncControl::ServerDevice &s : c.servers())
            m_server->addItem(s.name, s.deviceId);
        if (const int i = m_server->findData(keep); i >= 0)
            m_server->setCurrentIndex(i);
    }
    int step = 0;
    const bool running = !c.puttingOnServer(&step).isEmpty();
    m_server->setEnabled(!running && m_server->count() > 1);
    m_progress->setVisible(running);
    if (running) {
        m_put->setEnabled(false);
        showStep(step);
        return;
    }
    const QString why = m_done ? QString() : c.putOnServerRefusal(m_folder, serverId());
    m_put->setEnabled(!m_done && why.isEmpty());
    m_state->setText(!m_result.isEmpty() ? m_result : why);
    m_state->setVisible(!m_state->text().isEmpty());
}

void PutOnServerDialog::showStep(int step)
{
    const QString now = step == 0   ? tr("Calling the server...")
                        : step == 1 ? tr("The server is copying the project...")
                        : step == 2 ? tr("The server is taking over the hosting...")
                                    : tr("The project is being encrypted for the server's key, too...");
    const auto [done, total] = liveSyncControl().puttingFiles();
    m_progress->setRange(0, step == 3 ? total : 0);
    m_progress->setValue(step == 3 ? done : 0);
    m_state->setText(now + QLatin1Char('\n') + tr("You can close this window and go on writing. It goes on by itself while Quillbinder runs."));
    m_state->show();
}

void PutOnServerDialog::begin()
{
    m_result.clear();
    m_done = false;
    const QPointer<PutOnServerDialog> here(this);
    const QString folder = m_folder;
    if (!syncedFolderFlow(this, folder) || !here || !earlierSharingFlow(this, folder)) // 0.114.0
        return;
    if (!here || folder != m_folder) // (the window was closed, or shows another project meanwhile)
        return;
    QString why;
    if (!liveSyncControl().putOnServer(m_folder, serverId(), &why))
        m_result = why;
    refresh();
}

PutOnServerDialog *showPutOnServerDialog(QWidget *parent, const QString &folder, const QString &title)
{
    static QPointer<PutOnServerDialog> d;
    if (!d || !d->isVisible())
        d = new PutOnServerDialog(parent);
    d->setProject(folder, title);
    d->show();
    d->raise();
    d->activateWindow();
    return d;
}

} // namespace livesync
} // namespace qb
