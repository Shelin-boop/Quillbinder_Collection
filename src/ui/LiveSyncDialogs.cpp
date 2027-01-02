#include "ui/LiveSyncDialogs.h"

#include "core/collab/KeyAccess.h"
#include "ui/AccessAsk.h"
#include "ui/Ask.h"
#include "ui/HintLabel.h"
#include "ui/ProjectCryptoUi.h"
#include "tools/QbWan.h"
#include "ui/QrCode.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHideEvent>
#include <QLineEdit>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QScreen>
#include <QListWidget>
#include <QMenu>
#include <QProgressBar>
#include <QScrollArea>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace qb {
namespace livesync {

DialogHooks &dialogHooks()
{
    static DialogHooks h;
    return h;
}

bool confirmAction(QWidget *parent, const QString &title, const QString &text, const QString &action)
{
    if (dialogHooks().confirm)
        return dialogHooks().confirm(parent, title, text, action);
    return ask::confirm(parent, title, text, action);
}

QString inputText(QWidget *parent, const QString &title, const QString &label)
{
    if (dialogHooks().inputText)
        return dialogHooks().inputText(parent, title, label);
    bool ok = false;
    const QString t = QInputDialog::getText(parent, title, label, QLineEdit::Normal, QString(), &ok);
    return ok ? t.trimmed() : QString();
}

QString pickItem(QWidget *parent, const QString &title, const QString &label, const QStringList &items)
{
    if (dialogHooks().pickItem)
        return dialogHooks().pickItem(parent, title, label, items);
    QInputDialog d(parent);
    d.setObjectName(QStringLiteral("liveSyncPick"));
    d.setWindowTitle(title);
    d.setLabelText(label);
    d.setComboBoxItems(items);
    d.setComboBoxEditable(false);
    // (Android 0.116.0) a long sentence above the list gets a second line; before, it made the window wider than a tablet that is held upright
    if (auto *text = d.findChild<QLabel *>()) {
        const int wide = text->sizeHint().width();
        text->setWordWrap(true);
        text->setMinimumWidth(qMin(wide, d.screen()->availableGeometry().width() - 80));
    }
    return d.exec() == QDialog::Accepted ? d.textValue() : QString();
}

bool earlierSharingFlow(QWidget *parent, const QString &folder)
{
    const LiveSyncControl::EarlierSharing s = liveSyncControl().earlierSharing(folder);
    if (!s.there)
        return true;
    const auto say = [](const char *text) { return QCoreApplication::translate("LiveSync", text); };
    const QString title = say(QT_TRANSLATE_NOOP("LiveSync", "This Project Was Shared Before"));
    const QString who = s.hostName.isEmpty() ? say(QT_TRANSLATE_NOOP("LiveSync", "Another device")) : QLatin1Char('"') + s.hostName + QLatin1Char('"');
    const QString when = QLocale().toString(s.last, QLocale::ShortFormat);
    QString text = s.sameName ? say(QT_TRANSLATE_NOOP("LiveSync", "A device named %1 shared this project from this same folder, the last time on %2. This device has the same name, so it was "
                                                                  "most likely this device itself, before Live Sync was set up anew.")).arg(who, when)
                              : say(QT_TRANSLATE_NOOP("LiveSync", "%1 shared this project from this same folder, the last time on %2. That may have been this device itself, before Live Sync was "
                                                                  "set up anew.")).arg(who, when);
    text += QStringLiteral("\n\n")
            + say(QT_TRANSLATE_NOOP("LiveSync", "If nobody shares it from this folder any more, press It Is Not Shared Any More. What Live Sync kept here for the earlier sharing is put aside, and "
                                                "the project is shared anew. No text is changed or deleted. The other devices join it once more."))
            + QStringLiteral("\n\n")
            + say(QT_TRANSLATE_NOOP("LiveSync", "If another device still shares it (from a cloud or network folder, for example), press Cancel. Join the project with Join a Project..., or choose "
                                                "Stop Sharing on that device first."));
    if (!confirmAction(parent, title, text, say(QT_TRANSLATE_NOOP("LiveSync", "It Is Not Shared Any More"))))
        return false;
    QString error;
    if (liveSyncControl().putEarlierSharingAside(folder, &error))
        return true;
    auto *box = new QMessageBox(QMessageBox::Warning, title, error, QMessageBox::Ok, parent);
    box->setObjectName(QStringLiteral("earlierSharingFailed"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setModal(false);
    box->show();
    return false;
}

bool stopSharingFlow(QWidget *parent, const QString &uuid)
{
    const collab::ProjectStatus p = liveSyncControl().model()->project(uuid);
    if (!p.valid)
        return false;
    int online = 0;
    for (const collab::ParticipantStatus &x : p.participants)
        if (x.online && !x.thisDevice)
            ++online;
    QString text;
    if (p.thisDeviceHosts())
        text = QCoreApplication::translate("LiveSync", "Stop sharing \"%1\"? The other devices keep their copies as projects of their own that "
                                                        "no longer follow this one.")
                   .arg(p.title);
    else
        text = QCoreApplication::translate("LiveSync", "Leave \"%1\"? The copy on this device stays as a project of its own that no longer "
                                                        "follows the host. Changes that are not sent yet stay on this device.")
                   .arg(p.title);
    if (online > 0)
        text += QLatin1Char(' ') + QCoreApplication::translate("LiveSync", "%n other device(s) (is|are) connected now.", nullptr, online);
    if (p.pendingChanges > 0)
        text += QLatin1Char(' ') + QCoreApplication::translate("LiveSync", "%n change(s) (is|are) not confirmed yet.", nullptr, p.pendingChanges);
    const QString action = p.thisDeviceHosts() ? QCoreApplication::translate("LiveSync", "Stop Sharing")
                                               : QCoreApplication::translate("LiveSync", "Leave");
    if (!confirmAction(parent, action, text, action))
        return false;
    liveSyncControl().actions()->stopSharing(uuid);
    return true;
}

bool leaveCopyFlow(QWidget *parent, const LiveSyncControl::CannotOpen &copy)
{
    QString text;
    switch (copy.why) {
    case LiveSyncControl::CannotOpen::Gone:
        text = QCoreApplication::translate("LiveSync", "Leave \"%1\"? The folder of this device's copy is not there any more:\n%2\nIf it is on a drive that is not connected, press Cancel and "
                                                       "connect the drive. After you have left the project, you can join it once more.");
        break;
    case LiveSyncControl::CannotOpen::Waiting:
        text = QCoreApplication::translate("LiveSync", "Leave \"%1\"? This device waits until another one lets it in, and nothing of the project is here yet. You can join it once more later.");
        break;
    case LiveSyncControl::CannotOpen::NoKey:
    case LiveSyncControl::CannotOpen::Damaged:
        text = QCoreApplication::translate("LiveSync", "Leave \"%1\"? This device's copy cannot be opened. It stays as it is in its folder, and nothing is deleted:\n%2\nAfter you have left the "
                                                       "project, you can join it once more. What you wrote here and did not send yet is not in the new copy.");
        break;
    }
    text = copy.why == LiveSyncControl::CannotOpen::Waiting ? text.arg(copy.title) : text.arg(copy.title, QDir::toNativeSeparators(copy.folder));
    const QString action = QCoreApplication::translate("LiveSync", "Leave");
    if (!confirmAction(parent, action, text, action))
        return false;
    accessWaitOver(copy.uuid, QString()); // (the window that waits for the answer goes)
    liveSyncControl().leaveCopy(copy.uuid);
    return true;
}

bool transferHostingFlow(QWidget *parent, const QString &uuid)
{
    QStringList names;
    QHash<QString, QString> ids;
    for (const AccessEntry &e : liveSyncControl().access(uuid))
        if (e.role == AccessEntry::Editor && e.mayHost && e.online) {
            names << e.name;
            ids.insert(e.name, e.deviceId);
        }
    if (names.isEmpty())
        return false;
    QString text = QCoreApplication::translate("LiveSync", "Hand hosting of this project to:");
    if (const QString server = liveSyncControl().mainServer(uuid); !server.isEmpty()) // (0.116.0)
        text = QCoreApplication::translate("LiveSync", "The server \"%1\" hosts this project whenever it is there.\nAnother device that you choose here keeps hosting it, until you hand it to the server again.").arg(server) +
               QStringLiteral("\n\n") + text;
    const QString pick = pickItem(parent, QCoreApplication::translate("LiveSync", "Transfer Hosting"), text, names);
    if (pick.isEmpty() || !ids.contains(pick))
        return false;
    liveSyncControl().transferHosting(uuid, ids.value(pick));
    return true;
}

QString groupedCode(const QString &digits)
{
    QString d = digits;
    d.remove(QLatin1Char(' '));
    if (d.size() == 6)
        return d.left(3) + QLatin1Char(' ') + d.mid(3);
    return d;
}

namespace {

QFont bigFont(const QWidget *w)
{
    QFont f = w->font();
    f.setPointSizeF(f.pointSizeF() * 2.6);
    f.setBold(true);
    return f;
}

void nonModal(QDialog *d)
{
    d->setModal(false);
    d->setAttribute(Qt::WA_DeleteOnClose);
}

QString roleText(AccessEntry::Role r)
{
    switch (r) {
    case AccessEntry::Editor:
        return QCoreApplication::translate("LiveSync", "Editor");
    case AccessEntry::Reader:
        return QCoreApplication::translate("LiveSync", "Reader");
    case AccessEntry::None:
        break;
    }
    return QCoreApplication::translate("LiveSync", "None");
}

} // namespace

QString lastActiveText(const collab::ProjectStatus &p)
{
    if (!p.lastActiveAt.isValid() || p.lastActiveName.isEmpty()
        || std::any_of(p.participants.cbegin(), p.participants.cend(), [](const collab::ParticipantStatus &x) { return x.online && !x.thisDevice; }))
        return QString();
    return QCoreApplication::translate("LiveSync", "Last active device: %1, seen on %2 at %3.")
        .arg(p.lastActiveName, QLocale().toString(p.lastActiveAt.date(), QLocale::ShortFormat), QLocale().toString(p.lastActiveAt.time(), QLocale::ShortFormat));
}

QString offlineText(const collab::ProjectStatus &p)
{
    QString t = !p.onlyReadsAway
                    ? QCoreApplication::translate("LiveSync", "Not connected. You can go on writing: your changes stay on this device and are brought "
                                                              "together with the others when the devices meet again.")
                : p.role == collab::ShareRole::Reader
                    ? QCoreApplication::translate("LiveSync", "Not connected. You see the project as it was when this device was connected last.")
                    : QCoreApplication::translate("LiveSync", "Not connected. The project can only be read on this device until it has reached the others "
                                                              "once.");
    if (const QString last = lastActiveText(p); !last.isEmpty())
        t += QLatin1Char(' ') + last;
    return t;
}

QString backupText(const collab::BackupStatus &b)
{
    QString state;
    switch (b.state) {
    case collab::BackupStatus::None:
        state = QCoreApplication::translate("LiveSync", "No backup yet");
        break;
    case collab::BackupStatus::Running:
        state = QCoreApplication::translate("LiveSync", "Backup running");
        break;
    case collab::BackupStatus::Done:
        state = QCoreApplication::translate("LiveSync", "Backup done");
        break;
    case collab::BackupStatus::Waiting:
        state = QCoreApplication::translate("LiveSync", "Backup waiting");
        break;
    case collab::BackupStatus::Incomplete:
        state = QCoreApplication::translate("LiveSync", "Backup incomplete");
        break;
    case collab::BackupStatus::Failed:
        state = QCoreApplication::translate("LiveSync", "Backup failed");
        break;
    }
    if (!b.detail.isEmpty())
        state += QStringLiteral(": ") + b.detail;
    if (b.lastSuccess.isValid())
        state += QStringLiteral(". ") + QCoreApplication::translate("LiveSync", "Last successful backup: %1")
                                            .arg(QLocale().toString(b.lastSuccess, QLocale::ShortFormat));
    return state;
}

// ================================================================== pairing

PairingDialog::PairingDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("pairingDialog"));
    setWindowTitle(tr("Pair a Device"));
    nonModal(this);
    auto *v = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("Open this window on both devices, in the same network: each then shows in the other's list. Pick the other "
                                "device on one of them. Both show the same six digits: compare them and confirm."),
                             this);
    intro->setWordWrap(true);
    hintlabel::style(intro);
    v->addWidget(intro);
    // item 180: over the internet the invitation is the way
    auto *far = new QLabel(tr("A device in another network needs no pairing here: share the project, then choose Invite over the Internet... in "
                              "the menu of the Live Sync button under the binder."),
                           this);
    far->setObjectName(QStringLiteral("pairFar"));
    far->setWordWrap(true);
    hintlabel::style(far);
    v->addWidget(far);
    m_invite = new QLabel(this); // 0.103.0 (item 213)
    m_invite->setObjectName(QStringLiteral("pairInvite"));
    m_invite->setWordWrap(true);
    m_invite->hide();
    v->addWidget(m_invite);
    m_state = new QLabel(this);
    m_state->setObjectName(QStringLiteral("pairState"));
    m_state->setWordWrap(true);
    v->addWidget(m_state);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("pairList"));
    m_list->setAccessibleName(tr("Devices with an open pairing window"));
    m_list->setMinimumHeight(90);
    v->addWidget(m_list);
    // item 179: what to do when nothing is found after some seconds
    m_hint = new QLabel(this);
    m_hint->setObjectName(QStringLiteral("pairHint"));
    m_hint->setWordWrap(true);
    m_hint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_hint->hide();
    v->addWidget(m_hint);
    auto *row = new QHBoxLayout;
    m_openWindow = new QPushButton(tr("Let This Device Be Found"), this);
    m_openWindow->setObjectName(QStringLiteral("pairOpenWindow"));
    m_pair = new QPushButton(tr("Pair With Selected Device"), this);
    m_pair->setObjectName(QStringLiteral("pairSelected"));
    m_address = new QPushButton(tr("Connect by Address..."), this);
    m_address->setObjectName(QStringLiteral("pairByAddress"));
    row->addWidget(m_openWindow);
    row->addWidget(m_pair);
    row->addWidget(m_address);
    row->addStretch(1);
    v->addLayout(row);

    m_codeBox = new QWidget(this);
    m_codeBox->setObjectName(QStringLiteral("pairCodeBox"));
    auto *cv = new QVBoxLayout(m_codeBox);
    m_other = new QLabel(m_codeBox);
    m_other->setObjectName(QStringLiteral("pairOther"));
    m_other->setAlignment(Qt::AlignHCenter);
    m_code = new QLabel(m_codeBox);
    m_code->setObjectName(QStringLiteral("pairCode"));
    m_code->setAlignment(Qt::AlignHCenter);
    m_code->setFont(bigFont(this));
    m_code->setMinimumHeight(QFontMetrics(m_code->font()).height() + 12);
    m_code->setAccessibleName(tr("Pairing code"));
    cv->addWidget(m_other);
    cv->addWidget(m_code);
    auto *crow = new QHBoxLayout;
    m_match = new QPushButton(tr("Codes Match"), m_codeBox);
    m_match->setObjectName(QStringLiteral("pairMatch"));
    m_differ = new QPushButton(tr("They Differ"), m_codeBox);
    m_differ->setObjectName(QStringLiteral("pairDiffer"));
    crow->addStretch(1);
    crow->addWidget(m_match);
    crow->addWidget(m_differ);
    crow->addStretch(1);
    cv->addLayout(crow);
    v->addWidget(m_codeBox);
    m_codeBox->hide();

    auto *close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("pairClose"));
    auto *crow2 = new QHBoxLayout;
    crow2->addStretch(1);
    crow2->addWidget(close);
    v->addLayout(crow2);

    LiveSyncControl &c = liveSyncControl();
    connect(m_openWindow, &QPushButton::clicked, this, [&c, this] {
        m_renewals = 0;
        m_answered = false;
        m_findable = !c.pairingWindowOpen();
        if (m_findable)
            c.openPairingWindow();
        else
            c.closePairingWindow();
        refreshState();
    });
    connect(m_pair, &QPushButton::clicked, this, [&c, this] {
        QListWidgetItem *it = m_list->currentItem();
        if (!it)
            return;
        m_answered = false;
        c.pairWith(it->data(Qt::UserRole).toString());
        m_state->setText(tr("Waiting for the other device..."));
    });
    connect(m_list, &QListWidget::itemDoubleClicked, m_pair, &QPushButton::click);
    connect(m_list, &QListWidget::currentRowChanged, this, [this] { refreshState(); });
    connect(m_address, &QPushButton::clicked, this, [&c, this] {
        const QString a = inputText(this, tr("Connect by Address"), tr("Address of the other device (name or number, and a port if it is not the usual one):"));
        if (a.isEmpty())
            return;
        c.pairWithAddress(a);
        m_state->setText(tr("Waiting for the other device..."));
    });
    connect(m_match, &QPushButton::clicked, this, [&c, this] {
        // the waiting text first: when this is the second device to answer, answerPairing() finishes the pairing at once
        // and the dialog's finished() slot sets "Paired" (it must not be overwritten afterward)
        m_match->setEnabled(false);
        m_differ->setEnabled(false);
        m_state->setText(tr("Waiting for the other device to confirm..."));
        c.answerPairing(true);
    });
    connect(m_differ, &QPushButton::clicked, this, [&c, this] {
        c.answerPairing(false);
        m_codeBox->hide();
        m_codeShown = false;
        m_findable = false; // (not found again by itself after codes that differed)
        m_state->setText(tr("Pairing stopped: the codes differ. Someone else may be between the devices; do not pair them."));
    });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(&c, &LiveSyncControl::discoveredChanged, this, &PairingDialog::refreshList);
    connect(&c, &LiveSyncControl::pairingWindowChanged, this, &PairingDialog::refreshState);
    connect(&c, &LiveSyncControl::pairingCode, this, &PairingDialog::showCode);
    connect(&c, &LiveSyncControl::pairingFinished, this, &PairingDialog::finished);
    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &PairingDialog::tick);
    m_timer->start();
    m_shown.start();
    refreshList();
    refreshState();
    // item 179: the window itself makes this device findable (before, a button had to be pressed for it, and with the window
    // open on both devices neither found the other); not when it opens to show a code
    QTimer::singleShot(0, this, [this] {
        if (!m_codeShown && !m_answered) {
            m_findable = true;
            renewWindow();
        }
    });
}

// The pairing window of the service closes after two minutes (and opens five times in ten minutes at most): while this window
// is open it is opened again, four times; after that the writer's button does it.
void PairingDialog::renewWindow()
{
    LiveSyncControl &c = liveSyncControl();
    if (!m_findable || m_codeShown || !isVisible() || !c.enabled() || c.pairingWindowOpen())
        return;
    if (m_renewals >= 4) {
        m_findable = false;
        refreshState();
        return;
    }
    ++m_renewals;
    c.openPairingWindow();
    refreshState();
}

void PairingDialog::tick()
{
    refreshList();
    renewWindow();
    refreshHint();
}

void PairingDialog::refreshHint()
{
    LiveSyncControl &c = liveSyncControl();
    const bool nothing = c.enabled() && !m_codeShown && !m_answered && m_list->count() == 0 && m_shown.elapsed() > 8000;
    if (nothing) {
        QStringList at;
        const QStringList own = c.addresses();
        for (const QString &a : own)
            at << QStringLiteral("%1:%2").arg(a).arg(c.port());
        QString t = tr("Nothing found yet. Is this window open on the other device too, and are both in the same network? A guest network, and "
                       "some routers, keep their devices apart.");
        if (!at.isEmpty())
            t += QLatin1Char(' ') + tr("You can also press Connect by Address... on the other device and type this device's address: %1").arg(at.mid(0, 3).join(tr(" or ")));
        m_hint->setText(t);
    }
    if (m_hint->isHidden() == nothing) {
        m_hint->setVisible(nothing);
        adjustSize();
    }
}

void PairingDialog::hideEvent(QHideEvent *e)
{
    QDialog::hideEvent(e);
    if (!e->spontaneous() && !isVisible() && m_findable && !m_codeShown && liveSyncControl().pairingWindowOpen())
        liveSyncControl().closePairingWindow(); // (this device is findable only while its window is open)
}

PairingDialog::~PairingDialog()
{
    // a dialog closed while a code waits for an answer counts as "They Differ" (nothing is paired by closing)
    if (m_codeShown)
        liveSyncControl().cancelPairing();
    if (!m_inviteTitle.isNull()) // (item 213) the invitation ends with the window
        liveSyncControl().setPairingAccess(QString(), AccessEntry::None);
}

void PairingDialog::refreshList()
{
    const QString keep = m_list->currentItem() ? m_list->currentItem()->data(Qt::UserRole).toString() : QString();
    QStringList now;
    for (const DiscoveredDevice &d : liveSyncControl().discovered())
        if (d.pairingOpen && !d.paired)
            now << d.key + QLatin1Char('\n') + (d.name.isEmpty() ? d.address : d.name);
    QStringList shown;
    for (int i = 0; i < m_list->count(); ++i)
        shown << m_list->item(i)->data(Qt::UserRole).toString() + QLatin1Char('\n') + m_list->item(i)->text();
    if (now == shown)
        return;
    m_list->clear();
    for (const QString &n : now) {
        const int nl = int(n.indexOf(QLatin1Char('\n')));
        auto *it = new QListWidgetItem(n.mid(nl + 1), m_list);
        it->setData(Qt::UserRole, n.left(nl));
        if (n.left(nl) == keep)
            m_list->setCurrentItem(it);
    }
    refreshState();
}

void PairingDialog::refreshState()
{
    LiveSyncControl &c = liveSyncControl();
    m_openWindow->setText(c.pairingWindowOpen() ? tr("Stop Being Found") : tr("Let This Device Be Found"));
    m_pair->setEnabled(c.enabled() && m_list->currentItem() != nullptr && !m_codeShown);
    m_address->setEnabled(c.enabled() && !m_codeShown);
    m_openWindow->setEnabled(c.enabled() && !m_codeShown);
    if (m_codeShown || m_answered) // (the result of a pairing stays to be read)
        return;
    if (!c.enabled())
        m_state->setText(tr("Live Sync is off. Turn it on in File > Options > Live Sync first."));
    else if (m_list->count() > 0)
        m_state->setText(tr("Pick the device to pair with, here or on the other device."));
    else if (c.pairingWindowOpen())
        m_state->setText(tr("Looking for the other device... This device can be found now."));
    else
        m_state->setText(tr("This device cannot be found now. Press Let This Device Be Found, or connect by address."));
}

void PairingDialog::showCode(const QString &otherName, const QString &code)
{
    m_codeShown = true;
    m_answered = false;
    m_hint->hide();
    m_other->setText(tr("Pairing with %1").arg(otherName));
    m_code->setText(groupedCode(code));
    m_match->setEnabled(true);
    m_differ->setEnabled(true);
    m_codeBox->show();
    adjustSize();
    m_state->setText(tr("Compare these digits with those on the other device. Press Codes Match only if the other device shows these same six digits now."));
    refreshState();
    show();
    raise();
}

void PairingDialog::finished(bool ok, const QString &text)
{
    m_codeShown = false;
    m_answered = ok;
    m_codeBox->hide();
    refreshState();
    m_state->setText(ok ? tr("Paired. %1").arg(text) : tr("Pairing failed. %1").arg(text));
    if (ok && m_inviting) { // (item 213) one device
        m_inviting = false;
        m_invite->setText(tr("The other device has access to \"%1\" now. There, choose Join a Project... in the Live Sync menu.").arg(m_inviteTitle));
    }
}

void PairingDialog::inviteInto(const QString &uuid, AccessEntry::Role role)
{
    LiveSyncControl &c = liveSyncControl();
    c.setPairingAccess(uuid, role);
    m_inviting = true;
    m_inviteTitle = c.model()->project(uuid).title;
    m_invite->setTextFormat(Qt::PlainText);
    m_invite->setText(role == AccessEntry::Reader
                          ? tr("The device you pair now gets access to \"%1\" as a reader. Open Pair a Device... on it too.").arg(m_inviteTitle)
                          : tr("The device you pair now gets access to \"%1\" as an editor. Open Pair a Device... on it too.").arg(m_inviteTitle));
    m_invite->show();
}

// ================================================================== join

JoinDialog::JoinDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("joinDialog"));
    setWindowTitle(tr("Join a Project"));
    nonModal(this);
    resize(520, 360);
    auto *v = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("Projects shared by your paired devices. Joining makes a full copy on this device, kept up to date "
                                "while you are connected."),
                             this);
    intro->setWordWrap(true);
    hintlabel::style(intro);
    v->addWidget(intro);
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("joinTree"));
    m_tree->setHeaderLabels({tr("Project"), tr("Shared by")});
    m_tree->setRootIsDecorated(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    v->addWidget(m_tree, 1);
    m_note = new QLabel(this);
    m_note->setObjectName(QStringLiteral("joinNote"));
    m_note->setWordWrap(true);
    v->addWidget(m_note);
    // 1.0 (card N4): a host over the internet: the code or the link of its invitation, or its QR code (the tablet's camera)
    auto *byCode = new QGroupBox(tr("Join with a Code (over the internet)"), this);
    byCode->setObjectName(QStringLiteral("joinByCode"));
    auto *bv = new QVBoxLayout(byCode);
    auto *codeHint = new QLabel(tr("The host chooses Invite over the Internet... in the Live Sync menu and sends you the code or the "
                                   "link (or shows the QR code). The code is good for 10 minutes and for one device; the host is "
                                   "asked to let this device in. Joining turns on sync over the internet."),
                                byCode);
    codeHint->setWordWrap(true);
    hintlabel::style(codeHint);
    bv->addWidget(codeHint);
    auto *cr = new QHBoxLayout;
    m_code = new QLineEdit(byCode);
    m_code->setObjectName(QStringLiteral("joinCodeField"));
    m_code->setPlaceholderText(tr("Paste the join code or the link"));
    m_code->setClearButtonEnabled(true);
    cr->addWidget(m_code, 1);
    m_scan = new QPushButton(tr("Scan QR Code..."), byCode);
    m_scan->setObjectName(QStringLiteral("joinScan"));
    m_scan->setVisible(bool(qrScanner())); // (the tablet's camera; elsewhere the code is pasted)
    cr->addWidget(m_scan);
    m_codeJoin = new QPushButton(tr("Join with Code"), byCode);
    m_codeJoin->setObjectName(QStringLiteral("joinCodeButton"));
    m_codeJoin->setEnabled(false);
    cr->addWidget(m_codeJoin);
    bv->addLayout(cr);
    m_codeNote = new QLabel(byCode);
    m_codeNote->setObjectName(QStringLiteral("joinCodeNote"));
    m_codeNote->setWordWrap(true);
    m_codeNote->hide();
    bv->addWidget(m_codeNote);
    v->addWidget(byCode);
    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("joinProgress"));
    m_progress->setRange(0, 100);
    m_progress->hide();
    v->addWidget(m_progress);
    auto *row = new QHBoxLayout;
    m_pairFirst = new QPushButton(tr("Pair a Device..."), this);
    m_pairFirst->setObjectName(QStringLiteral("joinPairFirst"));
    m_join = new QPushButton(tr("Join"), this);
    m_join->setObjectName(QStringLiteral("joinButton"));
    m_join->setEnabled(false);
    auto *close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("joinClose"));
    m_askCancel = new QPushButton(tr("Stop Asking"), this); // 0.103.0 (item 214)
    m_askCancel->setObjectName(QStringLiteral("joinAskCancel"));
    m_askCancel->hide();
    row->addWidget(m_pairFirst);
    row->addStretch(1);
    row->addWidget(m_askCancel);
    row->addWidget(m_join);
    row->addWidget(close);
    v->addLayout(row);

    LiveSyncControl &c = liveSyncControl();
    const auto changed = [this] { // the choice changed: the old reason is no longer about it
        const bool had = !m_joinError.isEmpty();
        m_joinError.clear();
        if (m_progress->isHidden() && (had || m_aboutCopy || !aboutCopy().isEmpty()))
            m_note->setText(aboutCopy());
        m_aboutCopy = !aboutCopy().isEmpty();
    };
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this, changed](const QTreeWidgetItem *now) {
        chosen();
        // (a list without a current line takes its first one when it gets the focus, and does not select it: that is nobody's choice, and what the window just said stays)
        if (!m_rebuilding && (!now || now->isSelected()))
            changed();
    });
    // (that first line is the current one already when it is chosen then: only the selection changes)
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this, changed] {
        if (const QTreeWidgetItem *now = m_tree->currentItem(); !m_rebuilding && now && now->isSelected())
            changed();
    });
    connect(m_join, &QPushButton::clicked, this, [&c, this] {
        QTreeWidgetItem *it = m_tree->currentItem();
        if (const int b = it ? it->data(0, Qt::UserRole + 2).toInt() : 0; b > 0) { // 0.115.0
            const LiveSyncControl::CannotOpen copy = m_broken.value(b - 1);
            if (leaveCopyFlow(this, copy)) {
                refresh();
                m_joinError = tr("You have left \"%1\". It is listed here again when the other device can be reached: then you can join it once more.").arg(copy.title);
                m_note->setText(m_joinError);
            }
            return;
        }
        if (it && !it->data(0, Qt::UserRole + 1).toString().isEmpty()) { // (item 214)
            ask(it->data(0, Qt::UserRole + 1).toString(), it->text(1));
            return;
        }
        if (!it || it->data(0, Qt::UserRole).toString().isEmpty())
            return;
        m_join->setEnabled(false);
        m_joinError.clear();
        m_progress->setRange(0, 100);
        m_progress->setValue(0);
        m_progress->show();
        m_note->setText(tr("Copying the project..."));
        c.join(it->data(1, Qt::UserRole).toString(), it->data(0, Qt::UserRole).toString());
    });
    connect(m_code, &QLineEdit::textChanged, this, [this](const QString &t) {
        QString why;
        const bool whole = collab::parseJoinCode(t, nullptr, &why);
        m_codeJoin->setEnabled(whole && m_progress->isHidden());
        m_codeNote->setVisible(!t.trimmed().isEmpty() && !whole);
        m_codeNote->setText(t.trimmed().isEmpty() || whole ? QString() : why);
    });
    connect(m_codeJoin, &QPushButton::clicked, this, [&c, this] {
        m_codeJoin->setEnabled(false);
        m_join->setEnabled(false);
        m_joinError.clear();
        m_progress->setValue(0);
        m_progress->show();
        m_codeNote->hide();
        m_note->setText(tr("Connecting to the host through the sync server..."));
        c.joinWithCode(m_code->text());
    });
    connect(m_scan, &QPushButton::clicked, this, [this] {
        if (const QrScanner &scan = qrScanner()) {
            QPointer<JoinDialog> self = this;
            scan(this, [self](const QString &code) {
                if (self && !code.isEmpty())
                    self->setCode(code);
            });
        }
    });
    connect(m_askCancel, &QPushButton::clicked, this, [&c] { c.cancelAskToJoin(); });
    connect(m_pairFirst, &QPushButton::clicked, this, [this] { showPairingDialog(parentWidget()); });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(&c, &LiveSyncControl::joinProgress, this, [this](const QString &, int percent, const QString &text) {
        endAsk(); // (the host said yes: the copy is under way)
        m_progress->setRange(0, 100);
        m_progress->show();
        m_progress->setValue(percent);
        if (!text.isEmpty())
            m_note->setText(text);
    });
    connect(&c, &LiveSyncControl::joinFinished, this, [this](const QString &, bool ok, const QString &folderOrError) {
        const bool asked = m_asking;
        endAsk();
        m_progress->hide();
        if (!ok && asked) { // (item 214) no sentence when the writer stopped it
            m_joinError = folderOrError;
            m_note->setText(m_joinError);
            m_listSignature.clear();
            refresh();
        } else if (ok) {
            m_note->setText(tr("The project is here. Opening it..."));
            emit openProject(folderOrError);
            this->close();
        } else {
            m_joinError = tr("The project could not be joined: %1").arg(folderOrError);
            m_note->setText(m_joinError);
            m_codeJoin->setEnabled(collab::parseJoinCode(m_code->text(), nullptr));
            m_listSignature.clear();
            refresh();
        }
    });
    connect(&c, &LiveSyncControl::discoveredChanged, this, &JoinDialog::refresh);
    connect(&c, &LiveSyncControl::enabledChanged, this, &JoinDialog::refresh);
    connect(c.model(), &collab::StatusModel::devicesChanged, this, &JoinDialog::refresh);
    // the list of the paired devices' projects is asked for in the background and is some seconds old (remoteProjects()): the
    // window reads it again now and then, so that a device paired a moment ago, or a project shared a moment ago, shows up by itself
    auto *again = new QTimer(this);
    again->setInterval(5000);
    connect(again, &QTimer::timeout, this, [this] {
        if (isVisible() && m_progress->isHidden())
            refresh();
    });
    again->start();
    refresh();
    const QString pending = takePendingJoinCode(); // (a link that was opened while no window was there)
    if (!pending.isEmpty())
        setCode(pending);
}

void JoinDialog::chosen()
{
    QTreeWidgetItem *it = m_tree->currentItem();
    const bool asks = it && !it->data(0, Qt::UserRole + 1).toString().isEmpty(), broken = it && it->data(0, Qt::UserRole + 2).toInt() > 0;
    m_join->setText(asks ? tr("Ask to Join") : broken ? tr("Leave...") : tr("Join"));
    m_join->setEnabled(!m_asking && it && (asks || !it->data(0, Qt::UserRole).toString().isEmpty()));
}

// 0.103.0 (item 214): the writer at the other device is asked to let this one in
void JoinDialog::ask(const QString &deviceId, const QString &name)
{
    m_asking = true;
    m_joinError.clear();
    m_join->setEnabled(false);
    m_codeJoin->setEnabled(false);
    m_tree->setEnabled(false);
    m_progress->setRange(0, 0);
    m_progress->show();
    m_askCancel->show();
    m_note->setTextFormat(Qt::PlainText);
    m_note->setText(tr("Asking at \"%1\". Allow it there: Quillbinder shows the question on that device.").arg(name));
    liveSyncControl().askToJoin(deviceId);
}

void JoinDialog::endAsk()
{
    if (!m_asking)
        return;
    m_asking = false;
    m_progress->setRange(0, 100);
    m_progress->hide();
    m_askCancel->hide();
    m_tree->setEnabled(true);
    m_codeJoin->setEnabled(collab::parseJoinCode(m_code->text(), nullptr));
    chosen();
}

void JoinDialog::hideEvent(QHideEvent *e)
{
    QDialog::hideEvent(e);
    if (m_asking && !e->spontaneous()) { // (the window is closed: the question is taken back)
        endAsk();
        liveSyncControl().cancelAskToJoin();
    }
}

void JoinDialog::setCode(const QString &codeOrLink)
{
    m_code->setText(codeOrLink.trimmed());
    m_code->setCursorPosition(0);
    if (m_codeJoin->isEnabled())
        m_codeJoin->setFocus();
}

void JoinDialog::choose(const QString &uuid)
{
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        if (m_tree->topLevelItem(i)->data(0, Qt::UserRole).toString() == uuid)
            m_tree->setCurrentItem(m_tree->topLevelItem(i));
}

void JoinDialog::refresh()
{
    LiveSyncControl &c = liveSyncControl();
    const QString keep = m_tree->currentItem() ? m_tree->currentItem()->data(0, Qt::UserRole).toString() : QString();
    const QString keepAsk = m_tree->currentItem() ? m_tree->currentItem()->data(0, Qt::UserRole + 1).toString() : QString();
    // LIVESYNC-9: rebuild the tree (which a screen reader announces) only when its content changed
    QString sig = c.enabled() ? QStringLiteral("on") : QStringLiteral("off");
    if (c.enabled()) {
        for (const RemoteProject &r : c.remoteProjects())
            sig += QLatin1Char('\n') + r.uuid + QLatin1Char('|') + r.title + QLatin1Char('|') + r.hostDeviceId + QLatin1Char('|') + r.hostName +
                   QLatin1Char('|') + (r.hostOnline ? QLatin1Char('1') : QLatin1Char('0'));
        m_broken = c.cannotOpen();
        for (const LiveSyncControl::CannotOpen &b : std::as_const(m_broken))
            sig += QLatin1Char('\n') + QStringLiteral("b|") + b.uuid + QLatin1Char('|') + b.title + QLatin1Char('|') + b.hostName + QLatin1Char('|') + QString::number(b.why);
        for (const auto &h : c.reachableHosts())
            sig += QLatin1Char('\n') + QStringLiteral("h|") + h.first + QLatin1Char('|') + h.second;
        for (const DiscoveredDevice &d : c.discovered())
            if (!d.paired)
                sig += QLatin1Char('\n') + QStringLiteral("d|") + d.name + QLatin1Char('|') + d.address;
    }
    if (sig == m_listSignature)
        return;
    m_listSignature = sig;
    m_rebuilding = true;
    m_tree->clear();
    if (!c.enabled()) {
        m_note->setText(tr("Live Sync is off. Turn it on in File > Options > Live Sync first."));
        m_rebuilding = false;
        return;
    }
    QStringList pairedWithProjects;
    for (const RemoteProject &r : c.remoteProjects()) {
        auto *it = new QTreeWidgetItem(m_tree, {r.title, r.hostOnline ? r.hostName : tr("%1 (not reachable)").arg(r.hostName)});
        it->setData(0, Qt::UserRole, r.uuid);
        it->setData(1, Qt::UserRole, r.hostDeviceId);
        if (!r.hostOnline)
            it->setFlags(it->flags() & ~Qt::ItemIsEnabled);
        if (r.uuid == keep)
            m_tree->setCurrentItem(it);
        pairedWithProjects << r.hostDeviceId;
    }
    // 0.115.0: this device's copies that cannot be opened: they were joined for good before, and their projects not offered any more
    for (int i = 0; i < m_broken.size(); ++i) {
        const LiveSyncControl::CannotOpen &b = m_broken.at(i);
        const bool waits = b.why == LiveSyncControl::CannotOpen::Waiting;
        auto *it = new QTreeWidgetItem(m_tree, {(waits ? tr("%1 (waits for access)") : tr("%1 (cannot be opened)")).arg(b.title), b.hostName});
        it->setData(0, Qt::UserRole, b.uuid);
        it->setData(0, Qt::UserRole + 2, i + 1);
        if (!waits)
            it->setToolTip(0, QDir::toNativeSeparators(b.folder));
        if (b.uuid == keep)
            m_tree->setCurrentItem(it);
    }
    // 0.103.0 (item 214): paired devices that can be reached and share nothing with this one yet: they can be asked (their names
    // only: what they share is their writer's to tell)
    for (const auto &h : c.reachableHosts())
        if (!pairedWithProjects.contains(h.first)) {
            auto *it = new QTreeWidgetItem(m_tree, {tr("Ask to Join"), h.second});
            it->setData(0, Qt::UserRole + 1, h.first);
            it->setToolTip(0, tr("Asks on that device to be let into one of its shared projects."));
            if (h.first == keepAsk)
                m_tree->setCurrentItem(it);
        }
    // hosts found in the network that are not paired: only a hint
    for (const DiscoveredDevice &d : c.discovered())
        if (!d.paired) {
            auto *it = new QTreeWidgetItem(m_tree, {tr("Pair first"), d.name.isEmpty() ? d.address : d.name});
            it->setFlags(it->flags() & ~Qt::ItemIsSelectable);
            it->setToolTip(0, tr("Pair this device first (Pair a Device...); then its projects are listed here."));
        }
    m_rebuilding = false;
    chosen();
    if (m_tree->topLevelItemCount() == 0 && m_joinError.isEmpty()) // (card N4: a join's end stays in view)
        m_note->setText(tr("No shared projects found. The device that shares the project must be paired with this one and must give it access: there, in "
                           "the menu of the Live Sync button, Hosted Projects... Or join with a code below."));
    else if (!m_progress->isVisible()) {
        m_note->setText(m_joinError.isEmpty() ? aboutCopy() : m_joinError);
        m_aboutCopy = m_joinError.isEmpty() && !aboutCopy().isEmpty();
    }
}

// 0.115.0: what is wrong with the chosen copy, and what helps; "" for every other row
QString JoinDialog::aboutCopy() const
{
    const QTreeWidgetItem *it = m_tree->currentItem();
    const int b = it ? it->data(0, Qt::UserRole + 2).toInt() : 0;
    if (b <= 0)
        return QString();
    switch (m_broken.value(b - 1).why) {
    case LiveSyncControl::CannotOpen::Gone: return tr("The folder of this device's copy is not there any more. Leave the project here, then you can join it once more.");
    case LiveSyncControl::CannotOpen::NoKey: return tr("No key on this device opens its copy. Leave the project here, then you can join it once more.");
    case LiveSyncControl::CannotOpen::Damaged: return tr("The files of this device's copy are damaged. Leave the project here, then you can join it once more.");
    case LiveSyncControl::CannotOpen::Waiting: return tr("This device waits until another one lets it in: the question is shown there.");
    }
    return QString();
}

// ================================================================== hosted projects

HostedProjectsDialog::HostedProjectsDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("hostedDialog"));
    setWindowTitle(tr("Hosted Projects"));
    nonModal(this);
    resize(560, 420);
    auto *v = new QVBoxLayout(this);
    m_projects = new QComboBox(this);
    m_projects->setObjectName(QStringLiteral("hostedProjects"));
    m_projects->setAccessibleName(tr("Project"));
    v->addWidget(m_projects);
    // 0.103.0 (item 213): a device that is not paired yet: the invitation, where the devices are
    m_invite = new QPushButton(tr("Invite..."), this);
    m_invite->setObjectName(QStringLiteral("hostedInvite"));
    auto *menu = new QMenu(m_invite);
    menu->setObjectName(QStringLiteral("hostedInviteMenu"));
    menu->addAction(tr("In This Network, as Editor..."), this, [this] { showNetworkInvite(parentWidget(), currentUuid(), AccessEntry::Editor); })
        ->setObjectName(QStringLiteral("hostedInviteEditor"));
    menu->addAction(tr("In This Network, as Reader..."), this, [this] { showNetworkInvite(parentWidget(), currentUuid(), AccessEntry::Reader); })
        ->setObjectName(QStringLiteral("hostedInviteReader"));
    m_inviteWan = menu->addAction(tr("Over the Internet..."), this, [this] { showInviteDialog(parentWidget(), currentUuid()); });
    m_inviteWan->setObjectName(QStringLiteral("hostedInviteWan"));
    connect(menu, &QMenu::aboutToShow, this, [this] {
        m_inviteWan->setEnabled(liveSyncControl().wanEnabled());
    });
    m_invite->setMenu(menu);
    auto *who = new QLabel(tr("Under Access, choose which of your paired devices may join this project: as Editor, or as Reader."), this);
    who->setObjectName(QStringLiteral("hostedWho"));
    who->setWordWrap(true);
    hintlabel::style(who);
    v->addWidget(who);
    m_devices = new QTreeWidget(this);
    m_devices->setObjectName(QStringLiteral("hostedDevices"));
    m_devices->setHeaderLabels({tr("Device"), tr("Access"), tr("State")});
    m_devices->setRootIsDecorated(false);
    m_devices->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    v->addWidget(m_devices, 1);
    auto *inviteRow = new QHBoxLayout;
    inviteRow->addWidget(m_invite);
    inviteRow->addStretch(1);
    v->addLayout(inviteRow);
    auto *hint = new QLabel(tr("The order of the list is the order in which devices take over hosting if this one is lost."), this);
    hint->setWordWrap(true);
    hintlabel::style(hint);
    v->addWidget(hint);
    m_backup = new QLabel(this);
    m_backup->setObjectName(QStringLiteral("hostedBackup"));
    m_backup->setWordWrap(true);
    v->addWidget(m_backup);
    auto *row = new QHBoxLayout;
    m_up = new QPushButton(tr("Move Up"), this);
    m_up->setObjectName(QStringLiteral("hostedUp"));
    m_down = new QPushButton(tr("Move Down"), this);
    m_down->setObjectName(QStringLiteral("hostedDown"));
    m_transfer = new QPushButton(tr("Transfer Hosting..."), this);
    m_transfer->setObjectName(QStringLiteral("hostedTransfer"));
    m_stop = new QPushButton(tr("Stop Sharing"), this);
    m_stop->setObjectName(QStringLiteral("hostedStop"));
    auto *close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("hostedClose"));
    row->addWidget(m_up);
    row->addWidget(m_down);
    row->addStretch(1);
    row->addWidget(m_transfer);
    row->addWidget(m_stop);
    row->addWidget(close);
    v->addLayout(row);

    LiveSyncControl &c = liveSyncControl();
    connect(m_projects, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { refreshAccess(); });
    auto move = [this](int by) {
        QTreeWidgetItem *it = m_devices->currentItem();
        if (!it)
            return;
        const int i = m_devices->indexOfTopLevelItem(it);
        const int j = i + by;
        if (j < 0 || j >= m_devices->topLevelItemCount())
            return;
        QStringList order;
        for (int k = 0; k < m_devices->topLevelItemCount(); ++k)
            order << m_devices->topLevelItem(k)->data(0, Qt::UserRole).toString();
        order.move(i, j);
        liveSyncControl().setPriority(currentUuid(), order);
        refreshAccess();
        m_devices->setCurrentItem(m_devices->topLevelItem(j));
    };
    connect(m_up, &QPushButton::clicked, this, [move] { move(-1); });
    connect(m_down, &QPushButton::clicked, this, [move] { move(1); });
    connect(m_transfer, &QPushButton::clicked, this, [this] { transferHostingFlow(this, currentUuid()); });
    connect(m_stop, &QPushButton::clicked, this, [this] { stopSharingFlow(this, currentUuid()); });
    connect(&c, &LiveSyncControl::accessChanged, this, [this](const QString &uuid) {
        if (uuid == currentUuid())
            refreshAccess();
    });
    connect(c.model(), &collab::StatusModel::projectsChanged, this, &HostedProjectsDialog::refreshProjects);
    connect(c.model(), &collab::StatusModel::projectChanged, this, [this](const QString &uuid) {
        if (uuid == currentUuid())
            refreshAccess();
    });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    refreshProjects();
}

QString HostedProjectsDialog::currentUuid() const { return m_projects->currentData().toString(); }

void HostedProjectsDialog::selectProject(const QString &uuid)
{
    const int i = m_projects->findData(uuid);
    if (i >= 0)
        m_projects->setCurrentIndex(i);
}

void HostedProjectsDialog::refreshProjects()
{
    const QString keep = currentUuid();
    QSignalBlocker b(m_projects);
    m_projects->clear();
    for (const collab::ProjectStatus &p : liveSyncControl().model()->projects())
        if (p.thisDeviceHosts())
            m_projects->addItem(p.title, p.uuid);
    const int i = m_projects->findData(keep);
    if (i >= 0)
        m_projects->setCurrentIndex(i);
    b.unblock();
    refreshAccess();
}

void HostedProjectsDialog::refreshAccess()
{
    const QString uuid = currentUuid();
    const QString keep = m_devices->currentItem() ? m_devices->currentItem()->data(0, Qt::UserRole).toString() : QString();
    m_devices->clear();
    const collab::ProjectStatus p = liveSyncControl().model()->project(uuid);
    const bool have = p.valid && p.thisDeviceHosts();
    m_stop->setEnabled(have);
    m_up->setEnabled(have);
    m_down->setEnabled(have);
    m_transfer->setEnabled(have);
    m_invite->setEnabled(have);
    m_backup->setText(have ? backupText(p.backup) : tr("This device hosts no shared project."));
    if (!have)
        return;
    for (const AccessEntry &e : liveSyncControl().access(uuid)) {
        auto *it = new QTreeWidgetItem(m_devices);
        it->setText(0, e.name);
        it->setData(0, Qt::UserRole, e.deviceId);
        it->setText(2, e.online ? tr("Online") : tr("Not connected"));
        auto *combo = new QComboBox(m_devices);
        combo->setObjectName(QStringLiteral("accessCombo:") + e.deviceId);
        combo->setAccessibleName(tr("Access of %1").arg(e.name));
        for (AccessEntry::Role r : {AccessEntry::Editor, AccessEntry::Reader, AccessEntry::None})
            combo->addItem(roleText(r), int(r));
        combo->setCurrentIndex(combo->findData(int(e.role)));
        const QString dev = e.deviceId;
        connect(combo, qOverload<int>(&QComboBox::activated), this, [this, combo, dev](int i) {
            liveSyncControl().setAccess(currentUuid(), dev, AccessEntry::Role(combo->itemData(i).toInt()));
        });
        m_devices->setItemWidget(it, 1, combo);
        if (e.deviceId == keep)
            m_devices->setCurrentItem(it);
    }
}

// ================================================================== recovery drafts

DraftsDialog::DraftsDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("draftsDialog"));
    setWindowTitle(tr("Recovery Drafts"));
    nonModal(this);
    resize(560, 360);
    auto *v = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("Changes that were kept on this device because they could not be sent. They are never deleted by "
                                "themselves."),
                             this);
    intro->setWordWrap(true);
    hintlabel::style(intro);
    v->addWidget(intro);
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("draftsTree"));
    m_tree->setHeaderLabels({tr("Time"), tr("Document"), tr("Why")});
    m_tree->setRootIsDecorated(false);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    v->addWidget(m_tree, 1);
    m_empty = new QLabel(tr("There are no recovery drafts."), this);
    m_empty->setObjectName(QStringLiteral("draftsEmpty"));
    v->addWidget(m_empty);
    m_note = new QLabel(this);
    m_note->setObjectName(QStringLiteral("draftNote"));
    m_note->setWordWrap(true);
    m_note->setAccessibleName(tr("What happened to the draft"));
    v->addWidget(m_note);
    auto *row = new QHBoxLayout;
    m_compare = new QPushButton(tr("Compare"), this);
    m_compare->setObjectName(QStringLiteral("draftCompare"));
    m_keep = new QPushButton(tr("Keep as Copy"), this);
    m_keep->setObjectName(QStringLiteral("draftKeep"));
    m_take = new QPushButton(tr("Take Over"), this);
    m_take->setObjectName(QStringLiteral("draftTake"));
    m_delete = new QPushButton(tr("Delete"), this);
    m_delete->setObjectName(QStringLiteral("draftDelete"));
    auto *close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("draftClose"));
    for (QPushButton *b : {m_compare, m_keep, m_take, m_delete})
        row->addWidget(b);
    row->addStretch(1);
    row->addWidget(close);
    v->addLayout(row);

    LiveSyncControl &c = liveSyncControl();
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &DraftsDialog::updateButtons);
    connect(m_compare, &QPushButton::clicked, this, [this] { liveSyncControl().compareDraft(currentId()); });
    connect(m_keep, &QPushButton::clicked, this, [this] { liveSyncControl().keepDraftAsCopy(currentId()); });
    connect(m_take, &QPushButton::clicked, this, [this] {
        const bool text = m_tree->currentItem() && m_tree->currentItem()->data(1, Qt::UserRole).toInt() == DraftInfo::Text;
        if (confirmAction(this, tr("Take Over"),
                          text ? tr("Take over this draft? The document is locked for you, a snapshot of its present text is made first, and "
                                    "the draft's text replaces it.")
                               : tr("Take over this draft? What it holds replaces what the project has now."),
                          tr("Take Over")))
            liveSyncControl().takeOverDraft(currentId());
    });
    connect(m_delete, &QPushButton::clicked, this, [this] {
        if (confirmAction(this, tr("Delete Draft"), tr("Delete this draft? Its text cannot be brought back."), tr("Delete Draft")))
            liveSyncControl().deleteDraft(currentId());
    });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(&c, &LiveSyncControl::draftsChanged, this, &DraftsDialog::refresh);
    connect(&c, &LiveSyncControl::draftNote, this, [this](const QString &t) { m_note->setText(t); });
    refresh();
}

QString DraftsDialog::currentId() const
{
    QTreeWidgetItem *it = m_tree->currentItem();
    return it ? it->data(0, Qt::UserRole).toString() : QString();
}

void DraftsDialog::setProject(const QString &uuid)
{
    m_uuid = uuid;
    refresh();
}

void DraftsDialog::refresh()
{
    const QString keep = currentId();
    m_tree->clear();
    for (const DraftInfo &d : liveSyncControl().drafts(m_uuid)) {
        auto *it = new QTreeWidgetItem(m_tree, {QLocale().toString(d.when, QLocale::ShortFormat), d.docTitle, d.reason});
        it->setData(0, Qt::UserRole, d.id);
        it->setData(1, Qt::UserRole, int(d.what));
        if (d.id == keep)
            m_tree->setCurrentItem(it);
    }
    m_empty->setVisible(m_tree->topLevelItemCount() == 0);
    updateButtons();
}

void DraftsDialog::updateButtons()
{
    const QTreeWidgetItem *it = m_tree->currentItem();
    const int what = it ? it->data(1, Qt::UserRole).toInt() : -1;
    m_compare->setEnabled(what == DraftInfo::Text);
    m_keep->setEnabled(what == DraftInfo::Text || what == DraftInfo::Snapshots);
    m_take->setEnabled(what == DraftInfo::Text || what == DraftInfo::Other);
    m_delete->setEnabled(what >= 0);
}

// ================================================================== opening

// ---------------------------------------------------------------- 1.0 (card N4): the invitation over the internet

InviteDialog::InviteDialog(const QString &uuid, bool makeCode, QWidget *parent) : QDialog(parent), m_uuid(uuid)
{
    setObjectName(QStringLiteral("inviteDialog"));
    setWindowTitle(tr("Invite over the Internet"));
    nonModal(this);
    auto *v = new QVBoxLayout(this);
    v->setSizeConstraint(QLayout::SetMinimumSize); // (the QR code keeps its size; the window cannot be made smaller than its content)
    const collab::ProjectStatus st = liveSyncControl().model()->project(uuid);
    m_intro = new QLabel(tr("Invite a device to \"%1\" over the internet. On the other device choose Join a Project... in the Live "
                            "Sync menu and paste the code or open the link (send it by a message you trust), or scan the QR code "
                            "with the tablet. The code is good for 10 minutes and for one device; you are asked before the device "
                            "comes in.")
                             .arg(st.title.toHtmlEscaped()),
                         this);
    m_intro->setWordWrap(true);
    v->addWidget(m_intro);
    auto *row = new QHBoxLayout;
    m_qr = new QLabel(this);
    m_qr->setObjectName(QStringLiteral("inviteQr"));
    m_qr->setAlignment(Qt::AlignCenter);
    m_qr->setVisible(qr::available());
    row->addWidget(m_qr);
    auto *fields = new QVBoxLayout;
    auto addField = [&](const QString &label, const QString &name, const QString &copyName, QLineEdit **field) {
        fields->addWidget(new QLabel(label, this));
        auto *r = new QHBoxLayout;
        *field = new QLineEdit(this);
        (*field)->setObjectName(name);
        (*field)->setReadOnly(true);
        r->addWidget(*field, 1);
        auto *copy = new QPushButton(tr("Copy"), this);
        copy->setObjectName(copyName);
        QLineEdit *f = *field;
        connect(copy, &QPushButton::clicked, this, [f] {
            if (!f->text().isEmpty())
                QApplication::clipboard()->setText(f->text());
        });
        r->addWidget(copy);
        fields->addLayout(r);
    };
    addField(tr("Join code:"), QStringLiteral("inviteCode"), QStringLiteral("inviteCopyCode"), &m_codeField);
    addField(tr("Link:"), QStringLiteral("inviteLink"), QStringLiteral("inviteCopyLink"), &m_linkField);
    m_time = new QLabel(this);
    m_time->setObjectName(QStringLiteral("inviteTime"));
    m_time->setWordWrap(true);
    fields->addWidget(m_time);
    fields->addStretch(1);
    row->addLayout(fields, 1);
    v->addLayout(row);
    m_askBox = new QWidget(this);
    m_askBox->setObjectName(QStringLiteral("inviteAsk"));
    auto *av = new QVBoxLayout(m_askBox);
    av->setContentsMargins(0, 0, 0, 0);
    m_ask = new QLabel(m_askBox);
    m_ask->setObjectName(QStringLiteral("inviteAskText"));
    m_ask->setWordWrap(true);
    QFont bold = m_ask->font();
    bold.setBold(true);
    m_ask->setFont(bold);
    av->addWidget(m_ask);
    auto *ab = new QHBoxLayout;
    auto *allow = new QPushButton(tr("Allow as Editor"), m_askBox);
    allow->setObjectName(QStringLiteral("inviteAllow"));
    auto *reader = new QPushButton(tr("Allow as Reader"), m_askBox);
    reader->setObjectName(QStringLiteral("inviteAllowReader"));
    auto *refuse = new QPushButton(tr("Refuse"), m_askBox);
    refuse->setObjectName(QStringLiteral("inviteRefuse"));
    ab->addWidget(allow);
    ab->addWidget(reader);
    ab->addStretch(1);
    ab->addWidget(refuse);
    av->addLayout(ab);
    m_askBox->hide();
    v->addWidget(m_askBox);
    m_result = new QLabel(this);
    m_result->setObjectName(QStringLiteral("inviteResult"));
    m_result->setWordWrap(true);
    v->addWidget(m_result);
    auto *buttons = new QHBoxLayout;
    m_new = new QPushButton(tr("New Code"), this);
    m_new->setObjectName(QStringLiteral("inviteNew"));
    auto *close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("inviteClose"));
    buttons->addWidget(m_new);
    buttons->addStretch(1);
    buttons->addWidget(close);
    v->addLayout(buttons);
    connect(allow, &QPushButton::clicked, this, [this] { answer(true, AccessEntry::Editor); });
    connect(reader, &QPushButton::clicked, this, [this] { answer(true, AccessEntry::Reader); });
    connect(refuse, &QPushButton::clicked, this, [this] { answer(false, AccessEntry::None); });
    connect(m_new, &QPushButton::clicked, this, &InviteDialog::newCode);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    LiveSyncControl &c = liveSyncControl();
    connect(&c, &LiveSyncControl::joinAsked, this, [this](const QString &u, const QString &name, const QString &title) {
        if (u == m_uuid)
            askJoin(name, title);
    });
    connect(&c, &LiveSyncControl::joinAskEnded, this, [this](const QString &u, const QString &name, bool joined) {
        if (u != m_uuid)
            return;
        m_askBox->hide();
        m_result->setText(joined ? tr("\"%1\" is paired with this device and has its access. Its copy of the project is being made.").arg(name)
                                 : tr("\"%1\" did not join.").arg(name));
        // (the code was used: a further device needs a new one)
        m_codeField->clear();
        m_linkField->clear();
        m_qr->clear();
        m_codeNow = collab::JoinCode();
        refreshTime();
    });
    m_tick = new QTimer(this);
    m_tick->setInterval(1000);
    connect(m_tick, &QTimer::timeout, this, &InviteDialog::refreshTime);
    m_tick->start();
    resize(720, 480);
    if (makeCode)
        newCode();
    else
        refreshTime();
}

InviteDialog::~InviteDialog()
{
    if (m_codeNow.isValid())
        liveSyncControl().endInvite(m_codeNow); // (closing the window ends the invitation)
}

void InviteDialog::newCode()
{
    LiveSyncControl &c = liveSyncControl();
    if (m_codeNow.isValid())
        c.endInvite(m_codeNow);
    QString why;
    m_codeNow = c.invite(m_uuid, &why);
    m_madeAt = QDateTime::currentMSecsSinceEpoch();
    m_result->clear();
    if (!m_codeNow.isValid()) {
        m_codeField->clear();
        m_linkField->clear();
        m_qr->clear();
        m_result->setText(why);
        refreshTime();
        return;
    }
    m_codeField->setText(m_codeNow.text());
    m_codeField->setCursorPosition(0);
    m_linkField->setText(m_codeNow.link());
    m_linkField->setCursorPosition(0);
    // (whole pixels per module, the picture about 260 pixels wide: a camera reads it from a screen)
    const QImage one = qr::encode(m_codeNow.link(), 1);
    const QImage img = qr::encode(m_codeNow.link(), one.isNull() ? 4 : qMax(3, 260 / one.width()));
    if (!img.isNull()) {
        m_qr->setPixmap(QPixmap::fromImage(img));
        m_qr->setFixedSize(img.size());
    }
    refreshTime();
}

void InviteDialog::refreshTime()
{
    if (!m_codeNow.isValid()) {
        m_time->setText(m_askBox->isVisible() ? QString() : tr("No code is open. New Code makes one."));
        return;
    }
    const qint64 left = collab::kJoinCodeMs - (QDateTime::currentMSecsSinceEpoch() - m_madeAt);
    if (left <= 0) {
        m_time->setText(tr("This code has run out. New Code makes another one."));
        m_codeField->clear();
        m_linkField->clear();
        m_qr->clear();
        liveSyncControl().endInvite(m_codeNow);
        m_codeNow = collab::JoinCode();
        return;
    }
    const qint64 s = (left + 999) / 1000;
    m_time->setText(tr("Good for %1:%2 more, for one device.").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0')));
}

void InviteDialog::askJoin(const QString &deviceName, const QString &title)
{
    m_ask->setText(tr("\"%1\" wants to join \"%2\". Let it in only if you sent the code to this device.").arg(deviceName, title));
    m_askBox->show();
    m_result->clear();
    show();
    raise();
    activateWindow();
}

void InviteDialog::answer(bool allow, AccessEntry::Role role)
{
    m_askBox->hide();
    m_result->setText(allow ? tr("Letting the device in...") : tr("Refused."));
    liveSyncControl().answerJoin(allow, role);
}

// ================================================================== a paired device asks to join (0.103.0, item 214)

AccessAskKeys AccessAskKeys::of(collab::KeyAccess *access, const QString &deviceId)
{
    if (!access)
        return {};
    const QPointer<collab::KeyAccess> k(access);
    return {[k](const QString &uuid) { return k ? k->rightHere(uuid) : crypto::projectkeys::Right::None; },
            [k, deviceId](const QString &uuid, crypto::projectkeys::Right right) {
                if (k)
                    k->expect(uuid, deviceId, right);
            },
            access->isMine(deviceId)};
}

AccessAskDialog::AccessAskDialog(const QString &deviceName, const QString &uuid, const Offers &offers, Answer answer, QWidget *parent, AccessAskKeys keys)
    : QDialog(parent), m_answer(std::move(answer)), m_keys(std::move(keys))
{
    setObjectName(QStringLiteral("accessAskDialog"));
    setWindowTitle(tr("A Device Asks to Join"));
    nonModal(this);
    auto *v = new QVBoxLayout(this);
    auto *text = new QLabel(tr("\"%1\", a device paired with this one, asks to join a project that you share. Allow it?").arg(deviceName), this);
    text->setObjectName(QStringLiteral("accessAskText"));
    text->setTextFormat(Qt::PlainText); // (the name comes from the other device)
    text->setWordWrap(true);
    v->addWidget(text);
    m_project = new QComboBox(this);
    m_project->setObjectName(QStringLiteral("accessAskProject"));
    m_project->setAccessibleName(tr("Project"));
    for (const auto &o : offers)
        if (uuid.isEmpty() || o.first == uuid)
            m_project->addItem(o.second, o.first);
    m_project->setEnabled(m_project->count() > 1);
    v->addWidget(m_project);
    m_whose = new accessui::WhoseBox(this);
    m_whose->hide();
    v->addWidget(m_whose);
    auto *row = new QHBoxLayout;
    auto *allow = new QPushButton(tr("Allow as Editor"), this);
    allow->setObjectName(QStringLiteral("accessAskEditor"));
    auto *reader = new QPushButton(tr("Allow as Reader"), this);
    reader->setObjectName(QStringLiteral("accessAskReader"));
    auto *refuse = new QPushButton(tr("Refuse"), this);
    refuse->setObjectName(QStringLiteral("accessAskRefuse"));
    allow->setEnabled(m_project->count() > 0);
    reader->setEnabled(m_project->count() > 0);
    for (QPushButton *b : {allow, reader, refuse})
        b->setAutoDefault(false); // (a key pressed by chance lets nobody in)
    row->addWidget(allow);
    row->addWidget(reader);
    row->addStretch(1);
    row->addWidget(refuse);
    v->addLayout(row);
    connect(allow, &QPushButton::clicked, this, [this] { give(AccessEntry::Editor); });
    connect(reader, &QPushButton::clicked, this, [this] { give(AccessEntry::Reader); });
    connect(refuse, &QPushButton::clicked, this, [this] { give(AccessEntry::None); });
    m_allow = allow;
    m_reader = reader;
    connect(m_project, &QComboBox::currentIndexChanged, this, [this] { follow(); });
    connect(m_whose, &accessui::WhoseBox::changed, this, [this] { follow(); });
    setMinimumWidth(420);
    refuse->setFocus();
    follow();
}

void AccessAskDialog::follow()
{
    using crypto::projectkeys::Right;
    const Right here = m_keys.rightHere ? m_keys.rightHere(m_project->currentData().toString()) : Right::None;
    const bool asks = here == Right::Own || here == Right::LetsIn;
    if (asks && m_whose->isHidden())
        m_whose->set(here, m_keys.mine);
    m_whose->setVisible(asks);
    const bool ready = m_project->count() > 0 && (!asks || m_whose->right() != Right::None);
    for (QPushButton *b : {m_allow, m_reader}) {
        b->setEnabled(ready);
        b->setToolTip(asks && !ready ? tr("Say whose device it is first.") : QString());
    }
    adjustSize();
}

void AccessAskDialog::give(AccessEntry::Role role)
{
    if (const Answer a = std::exchange(m_answer, Answer())) {
        const QString uuid = role == AccessEntry::None ? QString() : m_project->currentData().toString();
        if (!uuid.isEmpty() && !m_whose->isHidden() && m_keys.expect)
            m_keys.expect(uuid, m_whose->right());
        a(uuid, role);
    }
    done(QDialog::Accepted);
}

void AccessAskDialog::over()
{
    m_answer = Answer();
    done(QDialog::Rejected);
}

void AccessAskDialog::done(int r)
{
    if (const Answer a = std::exchange(m_answer, Answer())) // (closed without a choice)
        a(QString(), AccessEntry::None);
    QDialog::done(r);
}

VaultAskDialog::VaultAskDialog(const LiveSyncControl::VaultQuestion &q, Answer answer, Unlock unlock, QWidget *parent) : QDialog(parent), m_answer(std::move(answer))
{
    setObjectName(QStringLiteral("vaultAskDialog"));
    const bool emergency = q.kind == QLatin1String("emergency"), change = q.kind == QLatin1String("change"), locked = !q.needsKey.isEmpty();
    // 0.113.0: the device's own key, whose passphrase nobody knows: the key store has it
    const bool own = locked && q.needsKey == crypto::projectkeys::deviceKey().fingerprint;
    const QString needs = own ? tr("This device's key cannot be used just now, because the place where the program keeps its keys (the system's key store, or your Quillbinder PIN) "
                                   "did not answer.")
                              : tr("Your key is locked on this device: its passphrase is needed.");
    setWindowTitle(change ? tr("Change the Server's Locks") : emergency ? tr("Emergency Opening") : tr("Open the Server's Locks"));
    nonModal(this);
    auto *v = new QVBoxLayout(this);
    auto *text = new QLabel(change     ? tr("On the page of the server \"%1\", other locks were chosen for your encrypted projects. The server changes them only if you allow it here. Allow it?").arg(q.name)
                            : emergency ? tr("An Emergency Opening was asked for on the page of the server \"%1\". The server would open your encrypted projects without their locks, until "
                                           "it starts again. Allow it?").arg(q.name)
                                      : tr("The server \"%1\" has started. It asks this device to open its lock, so that the server can host your encrypted projects. Allow it?").arg(q.name),
                            this);
    text->setObjectName(QStringLiteral("vaultAskText"));
    text->setTextFormat(Qt::PlainText); // (the name comes from the other device)
    text->setWordWrap(true);
    v->addWidget(text);
    if (change) { // 0.115.0: what it is about (the names come from the server)
        QStringList kinds, l;
        for (const QString &k : q.change.locks)
            kinds << (k == QLatin1String("token") ? tr("a token (ESP32)") : k == QLatin1String("devices") ? tr("your own devices") : k == QLatin1String("file") ? tr("a key file on another device") : k);
        l << tr("Locks from then on: %1").arg(kinds.join(QStringLiteral(", ")));
        if (!q.change.added.isEmpty())
            l << tr("New devices that could open them: %1").arg(q.change.added.join(QStringLiteral(", ")));
        if (!q.change.devices.isEmpty())
            l << tr("Devices that go on: %1").arg(q.change.devices.join(QStringLiteral(", ")));
        if (!q.change.removed.isEmpty())
            l << tr("Devices that could not open them any more: %1").arg(q.change.removed.join(QStringLiteral(", ")));
        auto *what = new QLabel(l.join(QLatin1Char('\n')), this);
        what->setObjectName(QStringLiteral("vaultAskWhat"));
        what->setTextFormat(Qt::PlainText);
        what->setWordWrap(true);
        v->addWidget(what);
    }
    auto *why = new QLabel(change      ? tr("Allow it only if you have just pressed the button on that page yourself, and if you know every new device. If it was not you, somebody knows the "
                                           "password of that page: choose Don't Allow, and set another password.")
                           : emergency ? tr("Allow it only if you have just pressed the button on that page yourself.")
                           : locked  ? needs
                                     : tr("This device is not in the server's home network now, so you are asked first. If you do not know why the server starts now, choose Don't Allow."),
                           this);
    why->setObjectName(QStringLiteral("vaultAskWhy"));
    why->setWordWrap(true);
    hintlabel::style(why);
    v->addWidget(why);
    if ((emergency || change) && locked) {
        auto *key = new QLabel(needs, this);
        key->setObjectName(QStringLiteral("vaultAskKey"));
        key->setWordWrap(true);
        hintlabel::style(key);
        v->addWidget(key);
    }
    auto *row = new QHBoxLayout;
    auto *allow = new QPushButton(locked ? tr("Unlock Key and Allow...") : tr("Allow"), this);
    allow->setObjectName(QStringLiteral("vaultAskAllow"));
    auto *refuse = new QPushButton(tr("Don't Allow"), this);
    refuse->setObjectName(QStringLiteral("vaultAskRefuse"));
    for (QPushButton *b : {allow, refuse})
        b->setAutoDefault(false); // (a key pressed by chance opens nothing)
    row->addStretch(1);
    row->addWidget(allow);
    row->addWidget(refuse);
    v->addLayout(row);
    connect(allow, &QPushButton::clicked, this, [this, unlock = std::move(unlock), key = q.needsKey] {
        const QPointer<VaultAskDialog> alive(this);
        if (!key.isEmpty() && (!unlock(this, key) || !alive)) // (the passphrase window was closed, or the question is over meanwhile)
            return;
        if (const Answer a = std::exchange(m_answer, Answer()))
            a(true);
        done(QDialog::Accepted);
    });
    connect(refuse, &QPushButton::clicked, this, [this] { done(QDialog::Rejected); });
    setMinimumWidth(460);
    refuse->setFocus();
}

bool VaultAskDialog::askPassphrase(QWidget *parent, const QString &fingerprint)
{
    if (fingerprint == crypto::projectkeys::deviceKey().fingerprint) { // 0.113.0
        QString why;
        if (crypto::projectkeys::readyDeviceKey(&why))
            return true;
        QMessageBox box(QMessageBox::Warning, tr("Open the Server's Locks"), why, QMessageBox::Ok, parent);
        box.setObjectName(QStringLiteral("deviceKeyUnavailable"));
        box.exec();
        return false;
    }
    return ui::unlockKey(parent, fingerprint, tr("Unlock Your Key"), tr("The server's locks are opened with your key."));
}

void VaultAskDialog::over()
{
    m_answer = Answer();
    done(QDialog::Rejected);
}

void VaultAskDialog::done(int r)
{
    if (const Answer a = std::exchange(m_answer, Answer())) // (closed without a choice)
        a(false);
    QDialog::done(r);
}

namespace {
template <class D> D *openOne(QPointer<D> &slot, QWidget *parent)
{
    // a window that was closed is deleted at the next event round: never raise one that is about to go
    if (!slot || !slot->isVisible())
        slot = new D(parent);
    slot->show();
    slot->raise();
    slot->activateWindow();
    return slot;
}
} // namespace

// Item 201: a window that asks something (a pairing's code, a device that wants to join) must be answerable whatever is open: a
// modal window (the options) blocks every window that is not its own child. So the asking window becomes its child, and when
// that one closes it moves on to the window behind it instead of going with it.
class FrontKeeper : public QObject
{
public:
    static void keep(QDialog *d, QWidget *parent)
    {
        QWidget *front = QApplication::activeModalWidget();
        if (!front || front == d || d->isAncestorOf(front))
            front = parent ? parent->window() : nullptr;
        auto *k = static_cast<FrontKeeper *>(d->findChild<QObject *>(QStringLiteral("frontKeeper"), Qt::FindDirectChildrenOnly));
        if (!k)
            k = new FrontKeeper(d);
        k->over(front);
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (o == m_host && e->type() == QEvent::Hide && !e->spontaneous()) {
            QWidget *next = m_host->parentWidget();
            while (next && !next->window()->isVisible())
                next = next->window()->parentWidget();
            if (next)
                over(next->window());
        }
        return QObject::eventFilter(o, e);
    }

private:
    explicit FrontKeeper(QDialog *d) : QObject(d), m_dialog(d) { setObjectName(QStringLiteral("frontKeeper")); }
    void over(QWidget *front)
    {
        if (m_host)
            m_host->removeEventFilter(this);
        m_host = front;
        if (!front)
            return;
        front->installEventFilter(this);
        if (m_dialog->parentWidget() == front)
            return;
        const bool shown = m_dialog->isVisible();
        const QPoint at = m_dialog->pos();
        m_dialog->setParent(front, m_dialog->windowFlags()); // (hides it)
        if (shown) {
            m_dialog->move(at);
            m_dialog->show();
            m_dialog->raise();
            m_dialog->activateWindow();
        }
    }
    QDialog *m_dialog;
    QPointer<QWidget> m_host;
};

PairingDialog *showPairingDialog(QWidget *parent)
{
    static QPointer<PairingDialog> d;
    PairingDialog *p = openOne(d, parent);
    FrontKeeper::keep(p, parent);
    return p;
}
PairingDialog *showNetworkInvite(QWidget *parent, const QString &uuid, AccessEntry::Role role)
{
    PairingDialog *p = showPairingDialog(parent);
    p->inviteInto(uuid, role);
    return p;
}
AccessAskDialog *showAccessAsk(QWidget *parent, const QString &deviceId, const QString &deviceName, const QString &uuid)
{
    static QHash<QString, QPointer<AccessAskDialog>> open;
    if (AccessAskDialog *old = open.value(deviceId); old && old->isVisible()) // (a question that ended a moment ago)
        old->over();
    LiveSyncControl &c = liveSyncControl();
    auto *d = new AccessAskDialog(deviceName, uuid, c.projectsToOffer(deviceId),
                                  [deviceId](const QString &u, AccessEntry::Role role) { liveSyncControl().answerAccessAsk(deviceId, u, role); }, parent,
                                  AccessAskKeys::of(c.keys(), deviceId));
    open.insert(deviceId, d);
    QObject::connect(&c, &LiveSyncControl::accessAskEnded, d, [d, deviceId](const QString &id, bool) {
        if (id == deviceId)
            d->over();
    });
    FrontKeeper::keep(d, parent);
    d->show();
    d->raise();
    d->activateWindow();
    return d;
}
accessui::AskDialog *showAccessQuestion(QWidget *parent, const QString &uuid, const QString &deviceId)
{
    static QHash<QString, QPointer<accessui::AskDialog>> open;
    collab::KeyAccess *k = liveSyncControl().keys();
    if (!k)
        return nullptr;
    QPointer<accessui::AskDialog> &d = open[uuid + QLatin1Char('|') + deviceId];
    if (!d || !d->isVisible()) // (several windows of the program: it is asked once)
        d = new accessui::AskDialog(k, uuid, deviceId, parent);
    FrontKeeper::keep(d, parent);
    d->show();
    d->raise();
    d->activateWindow();
    return d;
}
static QHash<QString, QPointer<accessui::WaitDialog>> &waitDialogs()
{
    static QHash<QString, QPointer<accessui::WaitDialog>> open;
    return open;
}
static QPointer<JoinDialog> &theJoinDialog()
{
    static QPointer<JoinDialog> d;
    return d;
}
void accessWaitOver(const QString &uuid, const QString &folder)
{
    accessui::WaitDialog *d = waitDialogs().value(uuid);
    if (!d || !d->isVisible())
        return;
    if (theJoinDialog() && theJoinDialog()->isVisible())
        d->close();
    else
        d->arrived(folder);
}
accessui::WaitDialog *showAccessWait(QWidget *parent, const QString &uuid)
{
    collab::KeyAccess *k = liveSyncControl().keys();
    if (!k)
        return nullptr;
    QPointer<accessui::WaitDialog> &d = waitDialogs()[uuid];
    if (!d || !d->isVisible())
        d = new accessui::WaitDialog(k, uuid, parent);
    FrontKeeper::keep(d, parent);
    d->show();
    d->raise();
    d->activateWindow();
    return d;
}
namespace {
QHash<QString, QPointer<VaultAskDialog>> &vaultAsksOpen()
{
    static QHash<QString, QPointer<VaultAskDialog>> open;
    return open;
}
} // namespace
bool isVaultAskOpen(const LiveSyncControl::VaultQuestion &q)
{
    const VaultAskDialog *d = vaultAsksOpen().value(q.server + QLatin1Char('|') + q.kind);
    return d && d->isVisible();
}
VaultAskDialog *showVaultAsk(QWidget *parent, const LiveSyncControl::VaultQuestion &q)
{
    QHash<QString, QPointer<VaultAskDialog>> &open = vaultAsksOpen();
    const QString which = q.server + QLatin1Char('|') + q.kind;
    if (VaultAskDialog *old = open.value(which); old && old->isVisible()) // (it is asked in every window of the program: the last one shows it)
        old->over();
    auto *d = new VaultAskDialog(q, [server = q.server, kind = q.kind](bool allow) { liveSyncControl().answerVault(server, kind, allow); }, &VaultAskDialog::askPassphrase, parent);
    open.insert(which, d);
    QObject::connect(&liveSyncControl(), &LiveSyncControl::vaultAskEnded, d, [d, which](const QString &server, const QString &kind) {
        if (server + QLatin1Char('|') + kind == which)
            d->over();
    });
    FrontKeeper::keep(d, parent);
    d->show();
    d->raise();
    d->activateWindow();
    return d;
}
JoinDialog *showJoinDialog(QWidget *parent) { return openOne(theJoinDialog(), parent); }
HostedProjectsDialog *showHostedProjectsDialog(QWidget *parent, const QString &uuid)
{
    static QPointer<HostedProjectsDialog> d;
    HostedProjectsDialog *h = openOne(d, parent);
    if (!uuid.isEmpty())
        h->selectProject(uuid);
    return h;
}
InviteDialog *showInviteDialog(QWidget *parent, const QString &uuid, bool makeCode)
{
    static QPointer<InviteDialog> d;
    if (d && d->isVisible() && d->uuid() == uuid) {
        FrontKeeper::keep(d, parent);
        d->raise();
        d->activateWindow();
        return d;
    }
    if (d)
        d->close();
    d = new InviteDialog(uuid, makeCode, parent);
    FrontKeeper::keep(d, parent);
    d->show();
    d->raise();
    d->activateWindow();
    return d;
}
DraftsDialog *showDraftsDialog(QWidget *parent, const QString &uuid)
{
    static QPointer<DraftsDialog> d;
    DraftsDialog *h = openOne(d, parent);
    h->setProject(uuid);
    return h;
}

// ---------------------------------------------------------------- 1.0 (card N3): Live Sync over the internet

QString wanRelaySentence(int code, const QString &server)
{
    const QString name = server.isEmpty() ? QCoreApplication::translate("LiveSync", "the sync server") : server;
    switch (code) {
    case QBWAN_OK:
        return QCoreApplication::translate("LiveSync", "Online at the sync server (%1).").arg(name);
    case QBWAN_RELAY_CONNECTING:
        return QCoreApplication::translate("LiveSync", "Connecting to the sync server (%1)...").arg(name);
    case QBWAN_RELAY_PIN:
        return QCoreApplication::translate("LiveSync", "The sync server (%1) does not show the key fingerprint of its server code. Paste "
                                                       "the server code again; if it is the right one, something between this "
                                                       "device and the server is not what it claims to be.").arg(name);
    case QBWAN_RELAY_CERT:
        return QCoreApplication::translate("LiveSync", "The certificate of the sync server (%1) is not valid for its name. Paste its "
                                                       "server code, which has the key fingerprint.").arg(name);
    case QBWAN_RELAY_NO_SECRET:
        return QCoreApplication::translate("LiveSync", "The sync server (%1) asks for a user name and a password. Type them in File > Options > "
                                                       "Live Sync, or paste the server code there.").arg(name);
    case QBWAN_RELAY_DENIED:
        return QCoreApplication::translate("LiveSync", "The sync server (%1) refused the login. Check the user name and the password in File > "
                                                       "Options > Live Sync, or paste the server code there again.").arg(name);
    case QBWAN_RELAY_UNREACHABLE:
        // (0.106.2, item 280: with what to do besides checking the address)
        return QCoreApplication::translate("LiveSync", "The sync server (%1) does not answer. Check the address and this device's "
                                                       "internet connection, try again later, or set up a sync server of your own.").arg(name);
    case QBWAN_RELAY_PROTOCOL:
        return QCoreApplication::translate("LiveSync", "The server at %1 is not a sync server this program knows.").arg(name);
    default:
        return QCoreApplication::translate("LiveSync", "The sync server (%1) is not reachable now.").arg(name);
    }
}

QString serverSilentText(const QString &server)
{
    const QString name = server.isEmpty() ? QCoreApplication::translate("LiveSync", "the sync server") : server;
    return QCoreApplication::translate("LiveSync", "The sync server (%1) does not answer. Try again later, or set up a sync server of your "
                                                   "own.").arg(name);
}

SyncServerDialog::SyncServerDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("syncServerDialog"));
    setWindowTitle(tr("Sync Server of This Project"));
    auto *v = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_address = new QLineEdit(this);
    m_address->setInputMethodHints(Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText); // (Android) as in the options
    m_address->setObjectName(QStringLiteral("syncServerAddress"));
    m_address->setPlaceholderText(tr("host name, IP address, or server code"));
    m_address->setMinimumWidth(m_address->fontMetrics().averageCharWidth() * 45);
    m_user = new QLineEdit(this);
    m_user->setObjectName(QStringLiteral("syncServerUser"));
    m_user->setPlaceholderText(tr("only if the server asks for it"));
    m_user->setInputMethodHints(Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText);
    m_password = new QLineEdit(this);
    m_password->setObjectName(QStringLiteral("syncServerPassword"));
    m_password->setEchoMode(QLineEdit::Password);
    form->addRow(tr("Sync server:"), m_address);
    form->addRow(tr("User name:"), m_user);
    form->addRow(tr("Password:"), m_password);
    v->addLayout(form);
    m_note = new QLabel(this);
    m_note->setObjectName(QStringLiteral("syncServerNote"));
    m_note->setWordWrap(true);
    m_note->hide();
    v->addWidget(m_note);
    v->addStretch(1);
    for (QLineEdit *e : {m_address, m_user, m_password})
        connect(e, &QLineEdit::textEdited, this, [this] { say(QString()); });
    m_box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(m_box, &QDialogButtonBox::accepted, this, &SyncServerDialog::accept);
    connect(m_box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(m_box);
}

void SyncServerDialog::say(const QString &note)
{
    m_note->setText(note);
    m_note->setVisible(!note.isEmpty());
}

void SyncServerDialog::accept()
{
    const QString text = m_address->text().trimmed(), typed = m_user->text().trimmed(), password = m_password->text();
    collab::WanServer s;
    if (text.startsWith(QLatin1String("qbserver1~"))) {
        QString why;
        if (!collab::parseServerCode(text, &s, &why))
            return say(why);
    } else {
        s.host = collab::cleanServerHost(text);
        if (s.host.isEmpty())
            return say(tr("Type the server's address, or paste its server code."));
        s.pin = prefWanPin(s.host);
    }
    const QString name = collab::cleanLoginName(typed);
    if (typed.isEmpty() && password.isEmpty()) {
        m_result = s;
        m_name.clear();
        return QDialog::accept();
    }
    if (typed.isEmpty())
        return say(tr("Type the user name as well."));
    if (name.isEmpty())
        return say(tr("This is not a user name of a sync server: it has only letters from a to z, digits, and . _ -"));
    if (password.isEmpty())
        return say(tr("Type the password for this user name as well."));
    say(tr("Setting up the login..."));
    m_box->button(QDialogButtonBox::Ok)->setEnabled(false);
    workOutLogin(name, password, this, [this, s, name](const QString &key) {
        m_result = s;
        m_result.secret = key;
        m_name = name;
        QDialog::accept();
    });
}

bool askSyncServer(QWidget *parent, collab::WanServer *server, QString *user)
{
    if (dialogHooks().syncServer)
        return dialogHooks().syncServer(parent, server, user);
    SyncServerDialog d(parent);
    if (d.exec() != QDialog::Accepted)
        return false;
    *server = d.server();
    *user = d.user();
    return true;
}

QString wanHelpText(const WanInfo &info, const QString &device)
{
    auto esc = [](const QString &t) { return t.toHtmlEscaped(); };
    QString h;
    h += QStringLiteral("<p>") +
         esc(QCoreApplication::translate("LiveSync", "Live Sync over the internet syncs only over a direct connection between the devices; the sync server only finds "
                "them and never carries project data.")) +
         QStringLiteral(" ");
    if (!device.isEmpty())
        h += esc(QCoreApplication::translate("LiveSync", "No direct connection to \"%1\" could be made, so this device does not sync with it now. Your changes are kept "
                    "and go out once the devices are connected.").arg(device));
    h += QStringLiteral("</p><p><b>") + esc(QCoreApplication::translate("LiveSync", "What this device knows")) + QStringLiteral("</b></p><ul>");
    if (!info.on)
        h += QStringLiteral("<li>") + esc(QCoreApplication::translate("LiveSync", "Live Sync over the internet is off.")) + QStringLiteral("</li>");
    else
        h += QStringLiteral("<li>") + esc(wanRelaySentence(info.relay, info.server)) + QStringLiteral("</li>");
    if (!info.error.isEmpty())
        h += QStringLiteral("<li>") + esc(info.error) + QStringLiteral("</li>");
    if (info.on) {
        const QString a = info.addresses.trimmed();
        h += QStringLiteral("<li>") + esc(a.isEmpty() ? QCoreApplication::translate("LiveSync", "This device's addresses: none known yet.") : QCoreApplication::translate("LiveSync", "This device's addresses: %1").arg(a)) +
             QStringLiteral("</li>");
        h += QStringLiteral("<li>") +
             esc(info.publicV4 ? QCoreApplication::translate("LiveSync", "One of them is a public IPv4 address.")
                               : QCoreApplication::translate("LiveSync", "None of them is a public IPv4 address.")) +
             QStringLiteral("</li>");
        h += QStringLiteral("<li>") +
             esc(info.publicV6 ? QCoreApplication::translate("LiveSync", "One of them is a public IPv6 address.")
                               : QCoreApplication::translate("LiveSync", "None of them is a public IPv6 address.")) +
             QStringLiteral("</li>");
        h += QStringLiteral("<li>") +
             esc(QCoreApplication::translate("LiveSync", "This device asks the router to open a port for it (UPnP, PCP or NAT-PMP). Whether the router did is not reported.")) +
             QStringLiteral("</li>");
    }
    h += QStringLiteral("</ul><p><b>") + esc(QCoreApplication::translate("LiveSync", "What you can try, on both devices")) + QStringLiteral("</b></p><ol>");
    h += QStringLiteral("<li>") +
         esc(QCoreApplication::translate("LiveSync", "Allow devices to open ports in the router by themselves (UPnP or PCP). On many routers this is a setting of the "
                "router's port sharing, for each device or for the whole network.")) +
         QStringLiteral("</li>");
    h += QStringLiteral("<li>") + esc(QCoreApplication::translate("LiveSync", "Turn on IPv6 in the router and on the device, on both sides.")) + QStringLiteral("</li>");
    h += QStringLiteral("<li>") +
         esc(QCoreApplication::translate("LiveSync", "Public Wi-Fi (hotels, trains, cafes) often blocks direct connections: use another network or a phone's hotspot. "
                "A mobile network may block them too, when the provider shares one address among many customers (CGNAT).")) +
         QStringLiteral("</li>");
    h += QStringLiteral("<li>") +
         esc(QCoreApplication::translate("LiveSync", "Otherwise sync in the same local network, or keep the project in a cloud folder.")) + QStringLiteral("</li></ol>");
    return h;
}

WanHelpDialog::WanHelpDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("liveSyncWanHelp"));
    setWindowTitle(tr("No Direct Connection"));
    nonModal(this);
    auto *v = new QVBoxLayout(this);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_text = new QLabel(scroll);
    m_text->setObjectName(QStringLiteral("liveSyncWanHelpText"));
    m_text->setWordWrap(true);
    m_text->setTextFormat(Qt::RichText);
    m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    scroll->setWidget(m_text);
    v->addWidget(scroll, 1);
    auto *row = new QHBoxLayout;
    row->addStretch(1);
    auto *close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("liveSyncWanHelpClose"));
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    row->addWidget(close);
    v->addLayout(row);
    resize(560, 520);
    connect(&liveSyncControl(), &LiveSyncControl::wanChanged, this, &WanHelpDialog::refresh);
    refresh();
}

void WanHelpDialog::setDevice(const QString &device)
{
    m_device = device;
    refresh();
}

void WanHelpDialog::refresh() { m_text->setText(wanHelpText(liveSyncControl().wanInfo(), m_device)); }

WanHelpDialog *showWanHelp(QWidget *parent, const QString &device)
{
    static QPointer<WanHelpDialog> d;
    WanHelpDialog *h = openOne(d, parent);
    h->setDevice(device);
    return h;
}

} // namespace livesync
} // namespace qb
