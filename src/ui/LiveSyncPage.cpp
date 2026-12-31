#include "ui/LiveSyncPage.h"
#include "ui/JoinLinks.h"
#include "core/TestSwitches.h"
#include "AppInfo.h"

#include "ui/HintLabel.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/LiveSyncWallet.h"
#include "ui/SecretPlace.h"
#include "ui/LinkOpen.h"
#include "core/collab/CoOp.h"
#include "core/collab/net/DeviceIdentity.h"
#include "tools/QbWan.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGridLayout>
#include <QSettings>
#include <QTimer>
#include <QIcon>
#include <QKeyEvent>
#include <QPixmap>
#include <QColorDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace qb {
namespace livesync {

LiveSyncPage::LiveSyncPage(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("liveSyncPage"));
    installWalletDialogs();
    auto *v = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("Live Sync keeps one project the same on several of your devices in the same network, while they are "
                                "connected. It is off until you turn it on. Content travels encrypted between your paired devices; "
                                "the files of a project that is not encrypted stay readable on each device, and so do ZIP backups "
                                "of such a project: use your device's own encryption and an encrypted backup drive."),
                             this);
    intro->setWordWrap(true);
    hintlabel::style(intro);
    v->addWidget(intro);

    m_on = new QCheckBox(tr("Turn on Live Sync"), this);
    m_on->setObjectName(QStringLiteral("liveSyncOn"));
    v->addWidget(m_on);
    m_reason = new QLabel(this);
    m_reason->setObjectName(QStringLiteral("liveSyncReason"));
    m_reason->setWordWrap(true);
    v->addWidget(m_reason);
    // 0.103.0 (item 212): switched on, and not started yet
    m_waitBox = new QWidget(this);
    auto *wb = new QHBoxLayout(m_waitBox);
    wb->setContentsMargins(20, 0, 0, 0);
    auto *waitText = new QLabel(tr("It starts when you use it or open a shared project. Until then, other devices cannot reach it."), m_waitBox);
    waitText->setWordWrap(true);
    hintlabel::style(waitText);
    waitText->setProperty("qbGuide", true);
    wb->addWidget(waitText, 1);
    m_start = new QPushButton(tr("Start Now"), m_waitBox);
    m_start->setObjectName(QStringLiteral("liveSyncStart"));
    wb->addWidget(m_start, 0, Qt::AlignTop);
    v->addWidget(m_waitBox);

    auto *form = new QFormLayout;
    m_name = new QLineEdit(this);
    m_name->setObjectName(QStringLiteral("liveSyncName"));
    m_name->setMaxLength(60);
    form->addRow(tr("This device's name:"), m_name);
    // 0.105.0 (item 250, Co-Op): the color this device writes in, for the others (each device its own)
    {
        auto *crow = new QHBoxLayout;
        auto *color = new QPushButton(this);
        color->setObjectName(QStringLiteral("liveSyncCoopColor"));
        auto *standard = new QPushButton(tr("Standard"), this);
        standard->setObjectName(QStringLiteral("liveSyncCoopColorStandard"));
        color->setToolTip(tr("When you write in a shared document, the others see your cursor and your new text in this color, "
                              "with this device's name beside it."));
        // 0.106.2 (item 262): without a color of its own the button shows the device's standard color, which comes from the device's
        // id; before Live Sync has made the id (at its first start) there is none yet, and the button says so (before: always grey)
        auto show = [color, standard] {
            const QString own = QSettings().value(QStringLiteral("livesync/coopColor")).toString();
            QColor c;
            QString text;
            if (QColor(own).isValid()) {
                c = QColor(own);
                text = c.name();
            } else if (const QString id = collab::net::DeviceIdentity::knownDeviceId(); !id.isEmpty()) {
                c = collab::coop::standardColor(id);
                text = tr("This device's standard color");
            } else {
                text = tr("Set when Live Sync starts");
            }
            if (c.isValid()) {
                QPixmap swatch(28, 14);
                swatch.fill(c);
                color->setIcon(QIcon(swatch));
            } else {
                color->setIcon(QIcon());
            }
            color->setText(text);
            color->setProperty("qbSwatch", c.isValid() ? c.name() : QString()); // (what the checks read)
            standard->setEnabled(QColor(own).isValid());
        };
        m_showCoopColor = show;
        show();
        connect(color, &QPushButton::clicked, this, [this, show] {
            if (QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                return;
            const QColor now(QSettings().value(QStringLiteral("livesync/coopColor")).toString());
            const QColor c = QColorDialog::getColor(now.isValid() ? now : QColor(Qt::blue), this, tr("Your Color in Co-Op"));
            if (!c.isValid())
                return;
            QSettings().setValue(QStringLiteral("livesync/coopColor"), c.name());
            show();
        });
        connect(standard, &QPushButton::clicked, this, [show] {
            QSettings().remove(QStringLiteral("livesync/coopColor"));
            show();
        });
        crow->addWidget(color);
        crow->addWidget(standard);
        crow->addStretch(1);
        form->addRow(tr("Your color in Co-Op:"), crow);
    }
    v->addLayout(form);
    m_keep = new QCheckBox(tr("Keep hosting when the last window is closed"), this);
    m_keep->setObjectName(QStringLiteral("liveSyncKeep"));
    // 0.103.1 (item 223): what happens either way, and when this computer is gone
    m_keep->setToolTip(tr("On: when you close %1, a small Live Sync window stays open (with an icon in the tray, where your system has one) "
                          "and keeps your shared projects reachable for the other devices. Off: closing %1 ends the hosting on this "
                          "computer. A Quillbinder server that is connected takes over at once; without one, a connected device that may host takes over "
                          "after about 30 seconds, as it does if this computer crashes or loses its connection.")
                           .arg(QStringLiteral(QB_APP_NAME)));
    v->addWidget(m_keep);
    // (Android 0.106.0) an app leaves no program of its own behind on Android: the hosting ends with the app (a connected device that may
    // host takes over), so the option is not offered
    m_keep->setChecked(false);
    m_keep->setVisible(false);
    m_keys = new QLabel(keyPlaceText(), this);
    m_keys->setObjectName(QStringLiteral("liveSyncKeyPlace"));
    m_keys->setWordWrap(true);
    hintlabel::style(m_keys);
    v->addWidget(m_keys);

    auto *dev = new QGroupBox(tr("Paired Devices"), this);
    auto *dv = new QVBoxLayout(dev);
    m_devices = new QTreeWidget(dev);
    m_devices->setObjectName(QStringLiteral("liveSyncDevices"));
    m_devices->setAccessibleName(tr("Paired Devices"));
    m_devices->setRootIsDecorated(false);
    m_devices->setHeaderLabels({tr("Name"), tr("Last seen")});
    m_devices->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_devices->setMinimumHeight(100);
    dv->addWidget(m_devices);
    // (one short line on the page, the whole in its tool tip: the rule of the Options window)
    auto *where = new QLabel(tr("In one network: pair the devices here, once. Over the internet: send an invitation, no pairing."), dev);
    where->setToolTip(tr("In the same network: pair the devices here, once. Over the internet: no pairing is needed; the device with "
                         "the project chooses Invite over the Internet..., the other one Join a Project... (both in the menu of the "
                         "Live Sync button under the binder)."));
    where->setObjectName(QStringLiteral("liveSyncWhereToStart"));
    where->setWordWrap(true);
    hintlabel::style(where);
    where->setProperty("qbGuide", true);
    dv->addWidget(where);
    auto *row = new QHBoxLayout;
    m_pair = new QPushButton(tr("Pair a Device..."), dev);
    m_pair->setObjectName(QStringLiteral("liveSyncPair"));
    m_remove = new QPushButton(tr("Remove"), dev);
    m_remove->setObjectName(QStringLiteral("liveSyncRemove"));
    row->addWidget(m_pair);
    row->addWidget(m_remove);
    row->addStretch(1);
    dv->addLayout(row);
    v->addWidget(dev);

    // 1.0 (card N3): over the internet (WAN): off by default, through a sync server that only connects the devices
    auto *wan = new QGroupBox(tr("Over the Internet"), this);
    wan->setObjectName(QStringLiteral("liveSyncWanGroup"));
    auto *wv = new QVBoxLayout(wan);
    m_wanOn = new QCheckBox(tr("Sync over the internet (WAN)"), wan);
    m_wanOn->setObjectName(QStringLiteral("liveSyncWanOn"));
    m_wanOn->setToolTip(tr("Devices that are not in the same network find each other through a sync server and then sync over "
                           "a direct connection. The server never carries project data."));
    wv->addWidget(m_wanOn);
    m_wanKeep = new QCheckBox(tr("Keep it on after a restart"), wan);
    m_wanKeep->setObjectName(QStringLiteral("liveSyncWanKeep"));
    m_wanKeep->setToolTip(tr("Off: sync over the internet is off again each time the program starts."));
    wv->addWidget(m_wanKeep);
    // 0.115.0: the server's address is typed in (the choice of the project's own public server and its notice are gone); a server that
    // asks for a login has two more fields
    auto *grid = new QGridLayout;
    m_wanServer = new QLineEdit(wan);
    m_wanServer->setObjectName(QStringLiteral("liveSyncWanServer"));
    m_wanServer->setPlaceholderText(tr("host name or IP address"));
    m_wanServer->setInputMethodHints(Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText); // (Android) the keyboard would begin with a capital and correct the name
    m_wanServer->setAccessibleName(tr("Sync server"));
    m_wanServer->setToolTip(tr("The address of the sync server that helps your devices find each other: your own or one that somebody runs for you. "
                               "A server code can be pasted here, too."));
    m_wanCode = new QPushButton(tr("Paste Server Code..."), wan);
    m_wanCode->setObjectName(QStringLiteral("liveSyncWanCode"));
    m_wanCode->setToolTip(tr("The server code that the sync server's install script printed: it holds the server's address, its "
                             "key fingerprint and what the server lets this device in by."));
    auto *serverLabel = new QLabel(tr("Sync server:"), wan);
    serverLabel->setBuddy(m_wanServer);
    grid->addWidget(serverLabel, 0, 0);
    grid->addWidget(m_wanServer, 0, 1, 1, 2);
    grid->addWidget(m_wanCode, 0, 3);
    m_wanUser = new QLineEdit(wan);
    m_wanUser->setObjectName(QStringLiteral("liveSyncWanUser"));
    m_wanUser->setPlaceholderText(tr("only if the server asks for it"));
    m_wanUser->setAccessibleName(tr("User name for the sync server"));
    m_wanUser->setInputMethodHints(Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText);
    m_wanUser->setToolTip(tr("Some sync servers let in only people with a user name and a password; whoever runs the server gives you both. Leave the "
                             "two fields empty for a server that is open to everyone, or when you pasted a server code."));
    m_wanPassword = new QLineEdit(wan);
    m_wanPassword->setObjectName(QStringLiteral("liveSyncWanPassword"));
    m_wanPassword->setEchoMode(QLineEdit::Password);
    m_wanPassword->setAccessibleName(tr("Password for the sync server"));
    m_wanPassword->setToolTip(tr("The password is not kept: this device keeps only a key made from it, in the place for passwords and keys."));
    auto *userLabel = new QLabel(tr("User name:"), wan), *passwordLabel = new QLabel(tr("Password:"), wan);
    userLabel->setBuddy(m_wanUser);
    passwordLabel->setBuddy(m_wanPassword);
    grid->addWidget(userLabel, 1, 0);
    grid->addWidget(m_wanUser, 1, 1);
    grid->addWidget(passwordLabel, 1, 2, Qt::AlignRight | Qt::AlignVCenter);
    grid->addWidget(m_wanPassword, 1, 3);
    grid->setColumnStretch(1, 1);
    wv->addLayout(grid);
    m_wanState = new QLabel(wan);
    m_wanState->setObjectName(QStringLiteral("liveSyncWanState"));
    m_wanState->setWordWrap(true);
    m_wanState->setTextInteractionFlags(Qt::TextSelectableByMouse);
    wv->addWidget(m_wanState);
    // 0.106.2 (item 280): when a chosen server does not answer, the way to a server of one's own (opened only by a click)
    m_wanGuide = new QLabel(QStringLiteral("<a href=\"%1\">%2</a>").arg(serverGuideUrl(), tr("How to set up a sync server of your own").toHtmlEscaped()), wan);
    m_wanGuide->setObjectName(QStringLiteral("liveSyncWanGuide"));
    m_wanGuide->setTextFormat(Qt::RichText);
    m_wanGuide->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    m_wanGuide->setToolTip(serverGuideUrl());
    m_wanGuide->hide();
    connect(m_wanGuide, &QLabel::linkActivated, this, [this](const QString &href) { links::open(this, href); });
    wv->addWidget(m_wanGuide);
    m_checkTimer = new QTimer(this);
    m_checkTimer->setSingleShot(true);
    {
        bool ok = false;
        const int ms = QB_TEST_ENV_INT("QB_LS_SERVER_CHECK_MS", &ok);
        m_checkTimer->setInterval(ok && ms > 0 ? ms : 20000); // (a server that has not answered in 20 s: no answer)
    }
    connect(m_checkTimer, &QTimer::timeout, this, [this] {
        if (m_check == QLatin1String("checking") && liveSyncControl().wanInfo().relay != QBWAN_OK)
            m_check = QStringLiteral("no answer");
        refreshWan();
    });
    auto *how = new QLabel(tr("Online alone connects nobody: invite the other device from the Live Sync button under the binder."), wan);
    how->setToolTip(tr("Being online at the same server connects nobody: devices connect only by an invitation. With a project shared, "
                       "choose Invite over the Internet... in the menu of the Live Sync button under the binder, and on the other "
                       "device Join a Project... in the same menu."));
    how->setObjectName(QStringLiteral("liveSyncWanHow"));
    how->setWordWrap(true);
    hintlabel::style(how);
    how->setProperty("qbGuide", true);
    wv->addWidget(how);
    auto *hrow = new QHBoxLayout;
    m_wanHelp = new QPushButton(tr("Connection Help..."), wan);
    m_wanHelp->setObjectName(QStringLiteral("liveSyncWanHelp"));
    hrow->addWidget(m_wanHelp);
    hrow->addStretch(1);
    wv->addLayout(hrow);
    v->addWidget(wan);

    auto *more = new QWidget(this);
    auto *mv = new QVBoxLayout(more);
    mv->setContentsMargins(20, 0, 0, 0);
    m_addresses = new QLabel(more);
    m_addresses->setObjectName(QStringLiteral("liveSyncAddresses"));
    m_addresses->setWordWrap(true);
    m_addresses->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mv->addWidget(m_addresses);
    m_byAddress = new QPushButton(tr("Connect by Address..."), more);
    m_byAddress->setObjectName(QStringLiteral("liveSyncByAddress"));
    auto *brow = new QHBoxLayout;
    brow->addWidget(m_byAddress);
    brow->addStretch(1);
    mv->addLayout(brow);
    v->addWidget(folded(tr("More Ways to Connect"), "liveSyncMore", more));

    auto *details = new QWidget(this);
    auto *tv = new QVBoxLayout(details);
    tv->setContentsMargins(20, 0, 0, 0);
    m_details = new QLabel(details);
    m_details->setObjectName(QStringLiteral("liveSyncDetails"));
    m_details->setWordWrap(true);
    m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);
    tv->addWidget(m_details);
    v->addWidget(folded(tr("Details"), "liveSyncDetailsFold", details));
    v->addStretch(1);

    LiveSyncControl &c = liveSyncControl();
    connect(m_on, &QCheckBox::toggled, this, [this](bool on) {
        if (m_loading)
            return;
        // (item 212: the first time, where this device keeps the key it makes now)
        if (on && !secretplace::ask(this)) {
            refresh();
            return;
        }
        liveSyncControl().setEnabled(on);
        refresh();
    });
    connect(m_start, &QPushButton::clicked, this, [this] {
        liveSyncControl().wake(); // (what keeps it from starting shows in the line below the switch)
        refresh();
    });
    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading && !m_name->text().trimmed().isEmpty())
            liveSyncControl().setDeviceName(m_name->text());
    });
    connect(m_keep, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading)
            liveSyncControl().setKeepHosting(on);
    });
    connect(m_pair, &QPushButton::clicked, this, [this] {
        if (readyForUse(window()))
            showPairingDialog(window());
    });
    connect(m_byAddress, &QPushButton::clicked, this, [this] {
        if (!readyForUse(window()))
            return;
        const QString a = inputText(this, tr("Connect by Address"), tr("Address of the other device (name or number, and a port if it is not the usual one):"));
        if (a.isEmpty())
            return;
        showPairingDialog(window());
        liveSyncControl().pairWithAddress(a);
    });
    connect(m_remove, &QPushButton::clicked, this, [this] {
        QTreeWidgetItem *it = m_devices->currentItem();
        if (!it)
            return;
        if (!confirmAction(this, tr("Remove Device"),
                           tr("Remove \"%1\"? It loses access to every project of this device at once, and has to be paired again to "
                              "take part.")
                               .arg(it->text(0)),
                           tr("Remove")))
            return;
        liveSyncControl().removeDevice(it->data(0, Qt::UserRole).toString());
    });
    connect(m_devices, &QTreeWidget::currentItemChanged, this, [this] { m_remove->setEnabled(m_devices->currentItem() != nullptr); });
    connect(m_wanOn, &QCheckBox::toggled, this, [this](bool on) {
        if (m_loading)
            return;
        if (on && !readyForUse(window())) {
            refreshWan();
            return;
        }
        // 1.0 (card N4): asked once, the first time: invitation links open the Join window of this program
        if (on && joinlink::answer() == joinlink::Answer::Unasked && (dialogHooks().confirm || !QB_TEST_ENV_SET("QB_NO_DIALOGS")))
            joinlink::setAnswer(confirmAction(this, tr("Invitation Links"),
                                              tr("Should invitation links (quillbinder://join?...) open Quillbinder's Join window on this "
                                                 "device? Nothing joins by itself: you confirm each join. The link handler is removed when "
                                                 "you turn sync over the internet off."),
                                              tr("Open Them Here"))
                                    ? joinlink::Answer::Yes
                                    : joinlink::Answer::No);
        liveSyncControl().setWanEnabled(on);
        if (on)
            serverChosen(); // (0.106.2, item 280: switched on, the server set is checked at once)
        else
            refreshWan();
    });
    connect(m_wanKeep, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loading)
            setPrefWanKeep(on);
    });
    connect(m_wanServer, &QLineEdit::editingFinished, this, &LiveSyncPage::addressTyped);
    connect(m_wanUser, &QLineEdit::editingFinished, this, &LiveSyncPage::loginTyped);
    connect(m_wanPassword, &QLineEdit::editingFinished, this, &LiveSyncPage::loginTyped);
    for (QLineEdit *e : {m_wanServer, m_wanUser, m_wanPassword})
        e->installEventFilter(this); // (Enter there does not close the options: the line below tells what the server says)
    connect(m_wanCode, &QPushButton::clicked, this, [this] {
        const QString code = inputText(this, tr("Paste Server Code"), tr("The server code (it starts with \"qbserver1~\"):"));
        if (!code.isEmpty())
            takeCode(code);
    });
    connect(m_wanHelp, &QPushButton::clicked, this, [this] { showWanHelp(window()); });
    connect(&c, &LiveSyncControl::wanChanged, this, &LiveSyncPage::refreshWan);
    connect(&c, &LiveSyncControl::enabledChanged, this, &LiveSyncPage::refresh);
    connect(c.model(), &collab::StatusModel::devicesChanged, this, &LiveSyncPage::refreshDevices);
    refresh();
}

QWidget *LiveSyncPage::folded(const QString &title, const char *name, QWidget *body)
{
    auto *w = new QWidget(this);
    auto *l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    auto *b = new QToolButton(w);
    b->setObjectName(QLatin1String(name));
    b->setText(title);
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setArrowType(Qt::RightArrow);
    b->setCheckable(true);
    b->setAutoRaise(true);
    l->addWidget(b);
    l->addWidget(body);
    body->setVisible(false);
    connect(b, &QToolButton::toggled, this, [b, body](bool open) {
        b->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
        body->setVisible(open);
    });
    return w;
}

void LiveSyncPage::refresh()
{
    LiveSyncControl &c = liveSyncControl();
    m_loading = true;
    const QString why = c.unavailableReason();
    m_on->setChecked(c.enabled());
    m_on->setEnabled(true); // (0.102.0) also after it could not be turned on: the writer tries again (a key store that was slow)
    m_reason->setText(why);
    m_reason->setVisible(!why.isEmpty());
    m_waitBox->setVisible(c.waiting());
    if (!m_name->hasFocus())
        m_name->setText(c.deviceName());
    m_keep->setChecked(c.keepHosting());
    m_keys->setText(keyPlaceText());
    const bool on = c.enabled();
    m_name->setEnabled(on);
    m_keep->setEnabled(on);
    m_pair->setEnabled(on);
    m_byAddress->setEnabled(on);
    const QStringList addr = c.addresses();
    m_addresses->setText(on ? (addr.isEmpty() ? tr("No address yet.") : tr("Addresses of this device: %1. Port: %2.").arg(addr.join(QStringLiteral(", ")), QString::number(c.port())))
                            : tr("Turn on Live Sync to see them."));
    // only what is no content: a short fingerprint, the protocol and round-trip times
    QStringList d;
    if (!c.fingerprint().isEmpty())
        d << tr("Fingerprint: %1").arg(c.fingerprint());
    if (!c.protocolText().isEmpty())
        d << tr("Protocol: %1").arg(c.protocolText());
    if (!c.roundTripText().isEmpty())
        d << tr("Round trips: %1").arg(c.roundTripText());
    m_details->setText(on && !d.isEmpty() ? d.join(QLatin1Char('\n')) : tr("Nothing to show."));
    if (m_showCoopColor)
        m_showCoopColor(); // (0.106.2, item 262: Live Sync may have made the device's id by now)
    m_loading = false;
    refreshDevices();
    refreshWan();
}

void LiveSyncPage::refreshWan()
{
    LiveSyncControl &c = liveSyncControl();
    const bool loading = m_loading;
    m_loading = true;
    const bool sync = c.enabled();
    const WanInfo w = c.wanInfo();
    m_wanOn->setChecked(c.wanEnabled());
    m_wanOn->setEnabled(sync);
    m_wanKeep->setChecked(prefWanKeep());
    m_wanKeep->setEnabled(sync);
    if (!m_wanServer->hasFocus())
        m_wanServer->setText(prefWanServer());
    m_wanServer->setEnabled(sync);
    // (what is being typed stays: the fields show the login kept for this server only while nobody has changed them)
    const QString user = prefWanUser(programWanServer().host);
    if (!m_wanUser->hasFocus() && !m_wanUser->isModified())
        m_wanUser->setText(user);
    m_wanUser->setEnabled(sync);
    m_wanPassword->setPlaceholderText(user.isEmpty() ? QString() : tr("kept"));
    m_wanPassword->setEnabled(sync);
    m_wanCode->setEnabled(sync);
    QString state;
    if (!sync)
        state = tr("Turn on Live Sync first.");
    else if (c.waiting() && c.wanEnabled())
        state = tr("On, and not connected yet: Live Sync has not started.");
    else if (!w.error.isEmpty())
        state = w.error;
    else if (!c.wanEnabled())
        state = programWanServer().isSet() ? tr("Off.") : tr("Off. Set a sync server first: type its address or paste its server code.");
    else if (!programWanServer().isSet())
        state = tr("No sync server is set: type its address or paste its server code.");
    else
        state = wanRelaySentence(w.relay, w.server);
    // 0.106.2 (item 280): a server chosen just now is checked: when it does not answer, the line says so with what to do, and the way
    // to a server of one's own shows below it
    if (m_check == QLatin1String("checking") && sync && c.wanEnabled()) {
        if (w.relay == QBWAN_OK && w.error.isEmpty()) {
            m_check = QStringLiteral("ok");
            m_checkTimer->stop();
        } else if (w.relay == QBWAN_RELAY_NO_SECRET || w.relay == QBWAN_RELAY_DENIED || w.relay == QBWAN_RELAY_PIN || w.relay == QBWAN_RELAY_CERT) {
            // 0.115.0: it answers, and says no: the line above says why (before, "does not answer" took its place after 20 seconds)
            m_check = QStringLiteral("refused");
            m_checkTimer->stop();
        } else if (w.relay == QBWAN_RELAY_UNREACHABLE || w.relay == QBWAN_RELAY_PROTOCOL) {
            m_check = QStringLiteral("no answer");
            m_checkTimer->stop();
        }
    } else if (!sync || !c.wanEnabled()) {
        m_check.clear();
        m_checkTimer->stop();
    }
    if (m_check == QLatin1String("no answer") && w.relay != QBWAN_OK)
        state = serverSilentText(w.server.isEmpty() ? prefWanServer() : w.server);
    else if (m_check == QLatin1String("no answer"))
        m_check = QStringLiteral("ok"); // (it answers after all)
    if (c.wanEnabled() && !w.noDirect.isEmpty())
        state += QLatin1Char(' ') + tr("No direct connection to \"%1\" the last time.").arg(w.noDirect);
    if (sync && !m_loginNote.isEmpty())
        state = m_loginNote;
    m_wanState->setText(state);
    m_wanState->setProperty("qbServerCheck", m_check);
    m_wanGuide->setVisible(m_check == QLatin1String("no answer"));
    m_loading = loading;
}

void LiveSyncPage::serverChosen()
{
    LiveSyncControl &c = liveSyncControl();
    if (c.enabled() && c.wanEnabled() && programWanServer().isSet()) {
        m_check = QStringLiteral("checking");
        m_checkTimer->start();
    } else {
        m_check.clear(); // (sync over the internet is off: the program stays offline, nothing is checked)
        m_checkTimer->stop();
    }
    refreshWan();
}

bool LiveSyncPage::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::KeyPress && (o == m_wanServer || o == m_wanUser || o == m_wanPassword)) {
        const int key = static_cast<QKeyEvent *>(e)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            if (o == m_wanServer)
                addressTyped();
            else
                loginTyped();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}

void LiveSyncPage::addressTyped()
{
    const QString text = m_wanServer->text().trimmed();
    if (m_loading || text == prefWanServer())
        return;
    if (text.startsWith(QLatin1String("qbserver1~"))) {
        takeCode(text);
        return;
    }
    setPrefWanServer(text);
    liveSyncControl().wanSettingsChanged();
    serverChosen();
    loginTyped(); // (the login may have been typed first)
}

void LiveSyncPage::takeCode(const QString &code)
{
    QString why;
    if (!applyServerCode(code, &why)) {
        m_wanState->setText(why);
        return;
    }
    // (a code with a login or a secret in it takes the place of what stood in the two fields; one without leaves them)
    collab::WanServer s;
    if (collab::parseServerCode(code, &s) && !s.secret.isEmpty()) {
        m_wanUser->clear(); // (this resets "modified")
        m_wanPassword->clear();
    }
    m_loginNote.clear();
    m_wanServer->setText(prefWanServer());
    liveSyncControl().wanSettingsChanged();
    serverChosen();
    loginTyped();
}

void LiveSyncPage::loginTyped()
{
    if (m_loading)
        return;
    const QString host = programWanServer().host, kept = prefWanUser(host);
    const QString typed = m_wanUser->text().trimmed(), password = m_wanPassword->text();
    const QString name = collab::cleanLoginName(typed);
    m_loginNote.clear();
    if (host.isEmpty()) {
        // (the address comes first; the login is kept when it is there)
    } else if (typed.isEmpty() && password.isEmpty()) {
        m_wanUser->setModified(false);
        if (!kept.isEmpty()) { // (the name was taken out: this server's login goes)
            forgetWanLogin(host);
            liveSyncControl().wanSettingsChanged();
            serverChosen();
            return;
        }
    } else if (typed.isEmpty()) {
        m_loginNote = tr("Type the user name as well.");
    } else if (name.isEmpty()) {
        m_loginNote = tr("This is not a user name of a sync server: it has only letters from a to z, digits, and . _ -");
    } else if (password.isEmpty()) {
        if (name != kept)
            m_loginNote = tr("Type the password for this user name as well.");
        else
            m_wanUser->setModified(false);
    } else if (password != m_working || name != m_workingName || host != m_workingHost) { // (Enter and leaving the field come one after the other)
        m_working = password;
        m_workingName = name;
        m_workingHost = host;
        m_loginNote = tr("Setting up the login...");
        // (kept also when the options are closed meanwhile: it takes a second or, on a tablet, several)
        QPointer<LiveSyncPage> page(this);
        workOutLogin(name, password, qApp, [page, host, name, password](const QString &key) {
            if (page && (page->m_working != password || page->m_workingName != name || page->m_workingHost != host))
                return; // (something else was typed meanwhile)
            QString why;
            const bool ok = keepWanLogin(host, name, key, &why);
            if (page) {
                page->m_working.clear();
                page->m_loginNote = ok ? QString() : why;
                if (ok && page->m_wanPassword->text() == password)
                    page->m_wanPassword->clear();
                if (ok && collab::cleanLoginName(page->m_wanUser->text()) == name)
                    page->m_wanUser->setText(name); // (this resets "modified")
            }
            liveSyncControl().wanSettingsChanged();
            if (page)
                page->serverChosen();
        });
    } else { // (Enter, and then the field was left: the same login is still being worked out)
        m_loginNote = tr("Setting up the login...");
    }
    refreshWan();
}

QString LiveSyncPage::serverGuideUrl() { return QStringLiteral("https://shelin-boop.github.io/Quillbinder_Collection/#sync-server"); }

void LiveSyncPage::refreshDevices()
{
    const QString keep = m_devices->currentItem() ? m_devices->currentItem()->data(0, Qt::UserRole).toString() : QString();
    m_devices->clear();
    for (const collab::DeviceStatus &d : liveSyncControl().model()->devices()) {
        if (!d.vaultOf.isEmpty()) // (0.112.0: it is there, and goes, with the name that was paired)
            continue;
        const QString seen = d.online ? tr("Online now") : (d.lastSeen.isValid() ? QLocale().toString(d.lastSeen, QLocale::ShortFormat) : tr("Never"));
        auto *it = new QTreeWidgetItem(m_devices, {d.needsRepairing ? tr("%1 (pair again)").arg(d.name) : d.name, seen});
        if (d.needsRepairing) // LIVESYNC-6
            it->setToolTip(0, tr("This device was paired by a version before 0.100.0, which Live Sync of this version does not work with. "
                                 "Update it to 0.100.0 or newer, remove it here and pair the two again."));
        it->setData(0, Qt::UserRole, d.deviceId);
        if (d.deviceId == keep)
            m_devices->setCurrentItem(it);
    }
    m_remove->setEnabled(m_devices->currentItem() != nullptr);
}

} // namespace livesync
} // namespace qb
