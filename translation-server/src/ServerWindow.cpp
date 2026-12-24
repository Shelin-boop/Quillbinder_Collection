#include "ServerWindow.h"

#include "Autostart.h"
#include "EngineWorker.h"
#include "Firewall.h"
#include "ModelStore.h"
#include "PairDialog.h"
#include "ServerCore.h"

#include "core/translation/Wire.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkInterface>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QSysInfo>
#include <QThread>
#include <QVBoxLayout>

#include <filesystem>

namespace qbts {

namespace {

QString gigabytes(qint64 bytes) { return QLocale().toString(double(bytes) / 1e9, 'f', 1); }

qint64 sizeOf(const tp::CatalogModel &m)
{
    qint64 n = 0;
    for (const tp::CatalogFile &f : m.files)
        n += f.size;
    return n;
}

// a step's title says whether it is done
QString stepTitle(int number, const QString &title, bool done)
{
    return done ? QStringLiteral("%1. %2  \u2713").arg(number).arg(title) : QStringLiteral("%1. %2").arg(number).arg(title);
}

} // namespace

QString ServerWindow::defaultName()
{
    const QString host = QSysInfo::machineHostName().section(QLatin1Char('.'), 0, 0).left(60);
    return host.isEmpty() || host == QLatin1String("localhost") ? tr("Translation server") : host;
}

ServerWindow::ServerWindow(ServerCore *core, EngineWorker *worker, tp::ModelStore *store, Firewall *firewall, QSettings *settings, QWidget *parent)
    : QWidget(parent)
    , m_core(core)
    , m_worker(worker)
    , m_store(store)
    , m_firewall(firewall)
    , m_settings(settings)
{
    setObjectName(QStringLiteral("serverWindow"));
    setWindowTitle(QStringLiteral("Quillbinder Translation Server"));
    auto *outer = new QVBoxLayout(this);
    outer->addWidget(buildHeader());
    auto *scroll = new QScrollArea(this);   // (a small screen)
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *body = new QWidget(scroll);
    auto *l = new QVBoxLayout(body);
    l->setContentsMargins(0, 0, 6, 0);
    l->addWidget(buildModel());
    l->addWidget(buildFirewall());
    l->addWidget(buildDevices());
    l->addWidget(buildSettings());
    l->addStretch(1);
    scroll->setWidget(body);
    outer->addWidget(scroll, 1);
    auto *bottom = new QHBoxLayout;
    auto *note = new QLabel(tr("Your texts travel encrypted and are kept nowhere on this computer."), this);
    note->setWordWrap(true);
    bottom->addWidget(note, 1);
    auto *quitButton = new QPushButton(tr("Quit"), this);
    quitButton->setObjectName(QStringLiteral("quit"));
    quitButton->setToolTip(tr("Ends the server. Closing the window does not: the server goes on, with its symbol in the taskbar."));
    connect(quitButton, &QPushButton::clicked, this, &ServerWindow::quit);
    bottom->addWidget(quitButton);
    outer->addLayout(bottom);
    buildTray();

    connect(m_core, &ServerCore::changed, this, &ServerWindow::refreshHeader);
    connect(m_core, &ServerCore::devicesChanged, this, [this] {
        refreshDevices();
        refreshHeader();   // ("Pair a device", "Connected: ...")
    });
    connect(m_worker, &EngineWorker::devicesKnown, this, [this] {
        const QSignalBlocker b(m_device);
        const QString chosen = m_settings->value(QStringLiteral("device"), QStringLiteral("auto")).toString();
        m_device->clear();
        m_device->addItem(tr("Automatic"), QStringLiteral("auto"));
        for (const qb::ai::Device &d : m_worker->devices())
            m_device->addItem(d.gpu ? d.name : tr("Processor (slow)"), d.choice());
        m_device->setCurrentIndex(qMax(0, m_device->findData(chosen)));
        refreshModel();
    });
    connect(m_worker, &EngineWorker::stateChanged, this, [this] {
        refreshModel();
        refreshHeader();
    });
    connect(m_store, &tp::ModelStore::progress, this, [this](const QString &, qint64 done, qint64 total) {
        m_progress->setVisible(true);
        m_progress->setRange(0, 1000);
        m_progress->setValue(total > 0 ? int(1000 * done / total) : 0);
        m_modelText->setText(tr("Downloading: %1 of %2 GB. You can go on with the next steps meanwhile.").arg(gigabytes(done), gigabytes(total)));
    });
    connect(m_store, &tp::ModelStore::finished, this, [this](const QString &, bool ok, const QString &message) {
        m_modelMessage = ok ? QString() : message;
        useModel();
        refresh();
    });
    connect(m_firewall, &Firewall::changed, this, &ServerWindow::refreshFirewall);
    connect(m_firewall, &Firewall::opened, this, [this](bool ok, const QString &detail) {
        m_open->setEnabled(true);
        if (!ok && !detail.isEmpty())
            QMessageBox::warning(this, windowTitle(), tr("The firewall could not be changed:") + QLatin1Char('\n') + detail);
    });
    m_blink.setInterval(450);
    connect(&m_blink, &QTimer::timeout, this, [this] {
        m_step = 1 - m_step;
        refreshHeader();
    });
    // the addresses of the computer and a firewall that was changed elsewhere
    m_minute.setInterval(60000);
    connect(&m_minute, &QTimer::timeout, this, [this] {
        if (isVisible())
            m_firewall->refresh(m_core->port());
        refreshDevices();
    });
    m_minute.start();

    useModel();
    m_firewall->refresh(m_core->port());
    refresh();
    // (a small screen, or everything drawn larger: the whole window stands above the taskbar, and the steps scroll)
    const QRect room = screen()->availableGeometry();
    const QSize frame(16, 40);   // (its title bar and edges)
    resize(QSize(640, 780).boundedTo(room.size() - frame));
    move(room.center() - QRect(QPoint(), size() + frame).center());
    restoreGeometry(m_settings->value(QStringLiteral("geometry")).toByteArray());
}

ServerWindow::~ServerWindow()
{
    if (m_copying)
        m_copying->wait();
}

// ---------------------------------------------------------------- the parts

QWidget *ServerWindow::buildHeader()
{
    auto *w = new QWidget(this);
    auto *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    m_picture = new QLabel(w);
    m_picture->setObjectName(QStringLiteral("statusPicture"));
    m_picture->setFixedSize(56, 56);
    l->addWidget(m_picture);
    auto *texts = new QVBoxLayout;
    m_title = new QLabel(w);
    m_title->setObjectName(QStringLiteral("statusTitle"));
    QFont f = m_title->font();
    f.setPointSizeF(f.pointSizeF() * 1.5);
    f.setBold(true);
    m_title->setFont(f);
    texts->addWidget(m_title);
    m_line = new QLabel(w);
    m_line->setObjectName(QStringLiteral("statusLine"));
    m_line->setWordWrap(true);
    texts->addWidget(m_line);
    l->addLayout(texts, 1);
    m_onButton = new QPushButton(w);
    m_onButton->setObjectName(QStringLiteral("turnOnOff"));
    m_onButton->setMinimumHeight(40);
    connect(m_onButton, &QPushButton::clicked, this, [this] { turn(!m_core->isOn()); });
    l->addWidget(m_onButton);
    return w;
}

QGroupBox *ServerWindow::buildModel()
{
    m_modelBox = new QGroupBox(this);
    m_modelBox->setObjectName(QStringLiteral("stepModel"));
    auto *g = new QGridLayout(m_modelBox);
    m_model = new QComboBox(m_modelBox);
    m_model->setObjectName(QStringLiteral("model"));
    for (const tp::CatalogModel &m : m_store->models(QStringLiteral("translator")))
        if (m.type == QLatin1String("gguf"))
            m_model->addItem(tr("%1, %2 GB").arg(m.title, gigabytes(sizeOf(m))), m.id);
    const int at = m_model->findData(m_settings->value(QStringLiteral("model")).toString());
    m_model->setCurrentIndex(qMax(0, at));
    connect(m_model, &QComboBox::currentIndexChanged, this, [this] { chooseModel(m_model->currentData().toString()); });
    g->addWidget(m_model, 0, 0, 1, 2);
    m_download = new QPushButton(m_modelBox);
    m_download->setObjectName(QStringLiteral("download"));
    connect(m_download, &QPushButton::clicked, this, [this] {
        if (m_store->busy())
            return m_store->cancel();
        m_modelMessage.clear();
        m_store->download(m_model->currentData().toString());
        refreshModel();
    });
    g->addWidget(m_download, 0, 2);
    m_file = new QPushButton(tr("Use a File..."), m_modelBox);
    m_file->setObjectName(QStringLiteral("useFile"));
    m_file->setToolTip(tr("Takes the model from a file that is on this computer already (its name ends in .gguf), instead of downloading it again."));
    connect(m_file, &QPushButton::clicked, this, &ServerWindow::takeFile);
    g->addWidget(m_file, 0, 3);
    m_progress = new QProgressBar(m_modelBox);
    m_progress->setObjectName(QStringLiteral("progress"));
    m_progress->setTextVisible(false);
    g->addWidget(m_progress, 1, 0, 1, 4);
    m_modelText = new QLabel(m_modelBox);
    m_modelText->setObjectName(QStringLiteral("modelText"));
    m_modelText->setWordWrap(true);
    g->addWidget(m_modelText, 2, 0, 1, 4);
    g->addWidget(new QLabel(tr("Works on:"), m_modelBox), 3, 0);
    m_device = new QComboBox(m_modelBox);
    m_device->setObjectName(QStringLiteral("device"));
    m_device->addItem(tr("Looking for graphics cards..."), QStringLiteral("auto"));
    connect(m_device, &QComboBox::currentIndexChanged, this, [this] {
        const QString choice = m_device->currentData().toString();
        m_settings->setValue(QStringLiteral("device"), choice);
        m_worker->setDevice(choice);
        refreshModel();
    });
    g->addWidget(m_device, 3, 1, 1, 3);
    g->setColumnStretch(1, 1);
    m_worker->setDevice(m_settings->value(QStringLiteral("device"), QStringLiteral("auto")).toString());
    return m_modelBox;
}

QGroupBox *ServerWindow::buildFirewall()
{
    m_firewallBox = new QGroupBox(this);
    m_firewallBox->setObjectName(QStringLiteral("stepFirewall"));
    auto *l = new QHBoxLayout(m_firewallBox);
    m_firewallText = new QLabel(m_firewallBox);
    m_firewallText->setObjectName(QStringLiteral("firewallText"));
    m_firewallText->setWordWrap(true);
    m_firewallText->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_firewallText, 1);
    m_open = new QPushButton(tr("Open the Firewall..."), m_firewallBox);
    m_open->setObjectName(QStringLiteral("openFirewall"));
    connect(m_open, &QPushButton::clicked, this, &ServerWindow::openFirewall);
    l->addWidget(m_open);
    return m_firewallBox;
}

QGroupBox *ServerWindow::buildDevices()
{
    m_devicesBox = new QGroupBox(this);
    m_devicesBox->setObjectName(QStringLiteral("stepDevices"));
    auto *g = new QGridLayout(m_devicesBox);
    m_devices = new QListWidget(m_devicesBox);
    m_devices->setObjectName(QStringLiteral("devices"));
    m_devices->setAccessibleName(tr("Paired devices"));
    m_devices->setMaximumHeight(110);
    connect(m_devices, &QListWidget::currentRowChanged, this, [this](int row) { m_remove->setEnabled(row >= 0); });
    g->addWidget(m_devices, 0, 0, 2, 1);
    m_pair = new QPushButton(tr("Pair a Device..."), m_devicesBox);
    m_pair->setObjectName(QStringLiteral("pair"));
    connect(m_pair, &QPushButton::clicked, this, &ServerWindow::pairDevice);
    g->addWidget(m_pair, 0, 1);
    m_remove = new QPushButton(tr("Remove..."), m_devicesBox);
    m_remove->setObjectName(QStringLiteral("removeDevice"));
    m_remove->setEnabled(false);
    connect(m_remove, &QPushButton::clicked, this, [this] {
        const QListWidgetItem *i = m_devices->currentItem();
        if (!i)
            return;
        QMessageBox box(QMessageBox::Question, windowTitle(),
                        tr("Remove %1? It can use this server again only after a new pairing.").arg(i->data(Qt::UserRole + 1).toString()),
                        QMessageBox::Cancel, this);
        QPushButton *yes = box.addButton(tr("Remove"), QMessageBox::DestructiveRole);
        box.setDefaultButton(QMessageBox::Cancel);
        const QByteArray pin = i->data(Qt::UserRole).toByteArray();
        box.exec();
        QString why;
        if (box.clickedButton() == yes && !m_core->removeDevice(pin, &why) && !why.isEmpty())
            QMessageBox::warning(this, windowTitle(), why);
    });
    g->addWidget(m_remove, 1, 1, Qt::AlignTop);
    m_devicesText = new QLabel(m_devicesBox);
    m_devicesText->setObjectName(QStringLiteral("devicesText"));
    m_devicesText->setWordWrap(true);
    m_devicesText->setTextInteractionFlags(Qt::TextSelectableByMouse);
    g->addWidget(m_devicesText, 2, 0, 1, 2);
    g->setColumnStretch(0, 1);
    return m_devicesBox;
}

QGroupBox *ServerWindow::buildSettings()
{
    auto *box = new QGroupBox(tr("Settings"), this);
    auto *f = new QFormLayout(box);
    m_autostart = new QCheckBox(tr("Start when I sign in to this computer"), box);
    m_autostart->setObjectName(QStringLiteral("autostart"));
    m_autostart->setChecked(autostart::isOn());
    connect(m_autostart, &QCheckBox::toggled, this, [this](bool on) {
        QString why;
        if (!autostart::set(on, &why)) {
            QMessageBox::warning(this, windowTitle(), why);
            const QSignalBlocker b(m_autostart);
            m_autostart->setChecked(autostart::isOn());
        }
    });
    f->addRow(m_autostart);
    m_rest = new QSpinBox(box);
    m_rest->setObjectName(QStringLiteral("restMinutes"));
    m_rest->setRange(0, 24 * 60);
    m_rest->setSuffix(tr(" minutes"));
    m_rest->setSpecialValueText(tr("never"));
    m_rest->setValue(m_settings->value(QStringLiteral("restMinutes"), 10).toInt());
    m_rest->setToolTip(tr("After this time without work the model leaves the memory of the graphics card, so that games and other programs have it "
                          "and the card saves power. The next text loads it again, which takes some seconds."));
    m_worker->setRestMinutes(m_rest->value());
    connect(m_rest, &QSpinBox::valueChanged, this, [this](int v) {
        m_settings->setValue(QStringLiteral("restMinutes"), v);
        m_worker->setRestMinutes(v);
    });
    f->addRow(tr("Free the graphics card after:"), m_rest);
    m_name = new QLineEdit(m_core->name(), box);
    m_name->setObjectName(QStringLiteral("name"));
    m_name->setMaxLength(60);
    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        const QString name = m_name->text().simplified().isEmpty() ? defaultName() : m_name->text().simplified();
        m_name->setText(name);
        m_settings->setValue(QStringLiteral("name"), name);
        m_core->setName(name);
    });
    f->addRow(tr("Name shown on the devices:"), m_name);
    m_port = new QSpinBox(box);
    m_port->setObjectName(QStringLiteral("port"));
    m_port->setRange(kLowestPort, 65535);
    m_port->setGroupSeparatorShown(false);
    m_port->setValue(m_core->port());
    m_port->setKeyboardTracking(false);
    m_port->setToolTip(tr("Only when another program uses this one. The devices find the new port by themselves; the firewall has to be opened for it "
                          "again."));
    connect(m_port, &QSpinBox::valueChanged, this, [this](int v) {
        m_settings->setValue(QStringLiteral("port"), v);
        const bool on = m_core->isOn() || !m_error.isEmpty();
        m_core->turnOff();
        m_core->setPort(quint16(v));
        if (on)
            turn(true);
        m_firewall->refresh(quint16(v));
    });
    f->addRow(tr("Port:"), m_port);
    return box;
}

void ServerWindow::buildTray()
{
    m_menu = new QMenu(this);
    m_menuState = m_menu->addAction(QString());
    m_menuState->setEnabled(false);
    m_menu->addSeparator();
    m_menuOn = m_menu->addAction(QString(), this, [this] { turn(!m_core->isOn()); });
    m_menu->addAction(tr("Pair a Device..."), this, [this] {
        present();
        pairDevice();
    });
    m_menu->addAction(tr("Open the Window"), this, &ServerWindow::present);
    m_menu->addSeparator();
    m_menu->addAction(tr("Quit"), this, &ServerWindow::quit);
    m_tray = new QSystemTrayIcon(this);
    m_tray->setContextMenu(m_menu);
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r != QSystemTrayIcon::Trigger && r != QSystemTrayIcon::DoubleClick)
            return;
        if (isVisible() && isActiveWindow())
            close();
        else
            present();
    });
}

// ---------------------------------------------------------------- what they show

void ServerWindow::refresh()
{
    refreshModel();
    refreshFirewall();
    refreshDevices();
    refreshHeader();
}

void ServerWindow::refreshModel()
{
    const QString id = m_model->currentData().toString();
    const tp::CatalogModel *m = m_store->model(id);
    const bool there = m && m_store->isInstalled(id), busy = m_store->busy(), copying = !m_copying.isNull();
    m_modelBox->setTitle(stepTitle(1, tr("Translation model"), there));
    m_model->setEnabled(!busy && !copying);
    m_download->setVisible(!there || busy);
    m_download->setText(busy ? tr("Stop") : tr("Download"));
    m_download->setEnabled(!copying);
    m_file->setVisible(!there && !busy);
    m_file->setEnabled(!copying);
    if (!busy)
        m_progress->setVisible(copying);
    m_device->setEnabled(m_worker->areDevicesKnown());
    if (busy || copying)
        return;
    bool card = false;
    for (const qb::ai::Device &d : m_worker->devices())
        card = card || d.gpu;
    QString t;
    if (!m_modelMessage.isEmpty())
        t = m_modelMessage;
    else if (m_worker->state() == Worker::State::Problem)
        t = tr("The model cannot work: %1").arg(m_worker->problem());
    else if (!there)
        t = id == QLatin1String("hy-mt3-7b") ? tr("The best choice for a graphics card with 8 GB of memory or more. It is downloaded once, from its maker's page on Hugging Face.")
                                             : tr("For a graphics card with 6 GB of memory; almost as good. It is downloaded once.");
    else if (!m_worker->deviceName().isEmpty() && m_worker->onProcessor())
        t = card && m_device->currentData().toString() == QLatin1String("auto")
                ? tr("It works on the processor, which is slow: the graphics card had not enough free memory. Close programs that use the card, or "
                     "choose the smaller model.")
                : tr("It works on the processor, which is slow.");
    else if (!m_worker->deviceName().isEmpty())
        t = tr("It works on %1.").arg(m_worker->deviceName());
    else if (m_worker->areDevicesKnown() && !card)
        t = tr("No graphics card was found that can do the work (is its driver installed, with Vulkan?). The processor does it, which is slow.");
    else
        t = tr("The model is ready. It is loaded when a device needs it.");
    m_modelText->setText(t);
}

void ServerWindow::refreshFirewall()
{
    const Firewall::State s = m_firewall->state();
    const quint16 port = m_core->port();
    m_firewallBox->setTitle(stepTitle(2, tr("Firewall"), s == Firewall::State::Open || s == Firewall::State::None));
    m_open->setVisible((s == Firewall::State::Closed || s == Firewall::State::Unknown) && !m_firewall->name().isEmpty());
    switch (s) {
    case Firewall::State::Open:
        m_firewallText->setText(tr("The firewall of this computer lets your devices in (port %1).").arg(port));
        break;
    case Firewall::State::None:
        m_firewallText->setText(tr("Windows Firewall is off on this computer. If another firewall is there, it has to let port %1 (TCP) in.").arg(port));
        break;
    case Firewall::State::Closed:
        m_firewallText->setText(tr("The firewall of this computer keeps your devices out. The button opens port %1 for your network; Windows "
                                   "asks for your permission.").arg(port));
        break;
    case Firewall::State::Unknown:
        m_firewallText->setText(m_firewall->name().isEmpty()
                                    ? tr("Looking...")
                                    : tr("Whether the firewall lets your devices in could not be found out. The button opens port %1 for your "
                                         "network; Windows asks for your permission.").arg(port));
        break;
    }
}

QStringList ServerWindow::addresses()
{
    QStringList out;
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
        const auto flags = i.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) || flags.testFlag(QNetworkInterface::IsLoopBack))
            continue;
        // the inner networks of virtual machines and containers: no other device reaches them
        static const QStringList inner{QStringLiteral("vEthernet (Default Switch"), QStringLiteral("vEthernet (WSL"), QStringLiteral("vEthernet (nat"),
                                       QStringLiteral("VMware Network Adapter"), QStringLiteral("VirtualBox")};
        if (std::any_of(inner.begin(), inner.end(), [&i](const QString &p) { return i.humanReadableName().startsWith(p); }))
            continue;
        for (const QNetworkAddressEntry &e : i.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && qb::translation::isLocalAddress(e.ip()))
                out << e.ip().toString();
    }
    out.removeDuplicates();
    return out;
}

QString ServerWindow::where() const
{
    const QStringList all = addresses();
    if (all.isEmpty())
        return tr("(this computer is in no network)");
    QStringList out;
    for (const QString &a : all)
        out << (m_core->port() == qb::translation::kServerPort ? a : a + QLatin1Char(':') + QString::number(m_core->port()));
    return out.join(tr(" or "));
}

void ServerWindow::refreshDevices()
{
    const QList<ServerCore::Device> all = m_core->devices();
    const QByteArray chosen = m_devices->currentItem() ? m_devices->currentItem()->data(Qt::UserRole).toByteArray() : QByteArray();
    m_devices->clear();
    for (const ServerCore::Device &d : all) {
        auto *i = new QListWidgetItem(d.connected ? tr("%1 (connected)").arg(d.name) : d.name, m_devices);
        i->setData(Qt::UserRole, d.pin);
        i->setData(Qt::UserRole + 1, d.name);
        i->setIcon([&] {
            QPixmap p(12, 12);
            p.fill(d.connected ? statusColor(Status::On) : statusColor(Status::Off));
            return QIcon(p);
        }());
        if (d.pin == chosen)
            m_devices->setCurrentItem(i);
    }
    m_remove->setEnabled(m_devices->currentRow() >= 0);
    m_devicesBox->setTitle(stepTitle(3, tr("Your devices"), !all.isEmpty()));
    m_devicesText->setText(all.isEmpty() ? tr("No device is paired yet. Only paired devices can use this server. Its address: %1").arg(where())
                                         : tr("The address of this server: %1").arg(where()));
}

QString ServerWindow::statusLine() const
{
    switch (m_status) {
    case Status::Off:
        return tr("No device can use the server.");
    case Status::Problem:
        return !m_error.isEmpty() ? m_error : tr("The model cannot work. Step 1 says why.");
    case Status::Setup:
        return tr("The model is missing: step 1.");
    case Status::Working:
        return m_lastDevice.isEmpty() ? tr("A text is being translated.") : tr("For %1.").arg(m_lastDevice);
    case Status::On:
        break;
    }
    const QList<ServerCore::Device> all = m_core->devices();
    if (all.isEmpty())
        return tr("Pair a device: step 3.");
    QStringList names;
    for (const ServerCore::Device &d : all)
        if (d.connected)
            names << d.name;
    const QString now = names.isEmpty() ? tr("Ready for your devices.") : tr("Connected: %1.").arg(names.join(QStringLiteral(", ")));
    return m_worker->state() == Worker::State::Loading ? now + QLatin1Char(' ') + tr("The model is being loaded.") : now;
}

void ServerWindow::refreshHeader()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_core->isWorking()) {
        m_lastDevice = m_core->workingFor();
        m_holdUntil = now + 900;   // (a sentence takes half a second: the picture would only flicker)
    }
    const Worker::State w = m_worker->state();
    m_status = !m_error.isEmpty()                                           ? Status::Problem
               : !m_core->isOn()                                            ? Status::Off
               : w == Worker::State::NoModel                                ? Status::Setup
               : w == Worker::State::Problem                                ? Status::Problem
               : m_core->isWorking() || now < m_holdUntil                   ? Status::Working
                                                                            : Status::On;
    if (m_status == Status::Working) {
        if (!m_blink.isActive())
            m_blink.start();
    } else {
        m_blink.stop();   // (nothing wakes the computer up while there is nothing to show)
        m_step = 0;
    }
    const QString title = m_status == Status::Off ? tr("Off") : m_status == Status::Working ? tr("Translating") : m_status == Status::Problem ? tr("Problem") : tr("On");
    const QIcon icon = statusIcon(m_status, m_step);
    m_picture->setPixmap(icon.pixmap(QSize(48, 48), devicePixelRatioF()));
    m_title->setText(title);
    m_line->setText(statusLine());
    m_onButton->setText(m_core->isOn() ? tr("Turn Off") : tr("Turn On"));
    m_menuState->setText(title + QStringLiteral(": ") + statusLine());
    m_menuOn->setText(m_core->isOn() ? tr("Turn Off") : tr("Turn On"));
    m_tray->setIcon(icon);
    m_tray->setToolTip(QStringLiteral("Quillbinder Translation Server\n%1: %2").arg(title, statusLine()));
    setWindowIcon(icon);
    setWindowTitle(QStringLiteral("Quillbinder Translation Server (%1)").arg(title));
}

// ---------------------------------------------------------------- what they do

void ServerWindow::turn(bool on)
{
    m_error.clear();
    if (on)
        m_core->turnOn(&m_error);
    else
        m_core->turnOff();
    m_settings->setValue(QStringLiteral("on"), on);
    if (!on)
        m_worker->rest();
    refresh();
}

void ServerWindow::chooseModel(const QString &id)
{
    m_settings->setValue(QStringLiteral("model"), id);
    m_modelMessage.clear();
    useModel();
    refresh();
}

void ServerWindow::useModel()
{
    const QString id = m_model->currentData().toString();
    const tp::CatalogModel *m = m_store->model(id);
    if (!m)
        return;
    const tp::ModelFiles f = m_store->files(id);
    m_worker->setModel({id, m->title, m->prompt, m_store->isInstalled(id) ? f.dir + QLatin1Char('/') + f.weights : QString()});
}

// The file goes into the server's folder (as a second name of the same file where the disk can do that, else as a copy); then the
// store checks it as it checks a download, and fetches what is still missing (the license text).
void ServerWindow::takeFile()
{
    const tp::CatalogModel *m = m_store->model(m_model->currentData().toString());
    if (!m || m_copying || m_store->busy())
        return;
    const QString from = QFileDialog::getOpenFileName(this, tr("Use a File"), QDir::homePath(), tr("Models (*.gguf)"));
    if (from.isEmpty())
        return;
    const tp::CatalogFile *wanted = nullptr;
    for (const tp::CatalogFile &f : m->files)
        if (f.name == m->weights)
            wanted = &f;
    if (!wanted || QFileInfo(from).size() != wanted->size) {
        m_modelMessage = tr("%1 is not the file of this model. It is called %2.").arg(QFileInfo(from).fileName(), m->weights);
        return refreshModel();
    }
    const QString dir = m_store->modelsDir() + QLatin1Char('/') + m->id, to = dir + QLatin1Char('/') + wanted->name, id = m->id;
    auto ok = std::make_shared<bool>(false);
    m_copying = QThread::create([from, dir, to, ok] {
        QDir().mkpath(dir);
        QFile::remove(to);
        std::error_code e;
        std::filesystem::create_hard_link(QFileInfo(from).canonicalFilePath().toStdU16String(), to.toStdU16String(), e);
        *ok = !e || QFile::copy(from, to);
    });
    connect(m_copying, &QThread::finished, this, [this, ok, id, thread = m_copying] {
        thread->deleteLater();
        m_copying = nullptr;
        if (*ok)
            m_store->download(id);
        else
            m_modelMessage = tr("The file could not be copied. Is there enough room on the disk?");
        refreshModel();
    });
    m_copying->start();
    m_progress->setRange(0, 0);
    m_modelMessage.clear();
    refreshModel();
    m_modelText->setText(tr("The file is being copied..."));
}

void ServerWindow::pairDevice()
{
    if (!m_core->isOn())
        turn(true);
    if (!m_core->isOn())
        return;
    PairDialog d(m_core, where(), this);
    d.exec();
}

void ServerWindow::openFirewall()
{
    m_open->setEnabled(false);   // (until the answer)
    m_firewall->open(m_core->port());
}

void ServerWindow::present()
{
    show();
    setWindowState(windowState() & ~Qt::WindowMinimized);
    raise();
    activateWindow();
}

// Closing the window does not end the server. Without a symbol in the taskbar the window is only made small,
// or nothing would show that the server is still there.
void ServerWindow::closeEvent(QCloseEvent *e)
{
    m_settings->setValue(QStringLiteral("geometry"), saveGeometry());
    if (m_quitting)
        return e->accept();   // (Qt asks every window before it quits: a no here kept the server running)
    if (!m_tray->isVisible()) {
        e->ignore();
        showMinimized();
        return;
    }
    if (m_core->isOn() && !m_settings->value(QStringLiteral("toldAboutTray"), false).toBool()) {
        m_settings->setValue(QStringLiteral("toldAboutTray"), true);
        m_tray->showMessage(QStringLiteral("Quillbinder Translation Server"), tr("The server goes on working. Its symbol here shows what it does and opens the window again."));
    }
    e->accept();
}

void ServerWindow::quit()
{
    m_settings->setValue(QStringLiteral("geometry"), saveGeometry());
    m_quitting = true;
    m_tray->hide();
    qApp->quit();
}

} // namespace qbts
