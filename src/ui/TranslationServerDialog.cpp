#include "ui/TranslationServerDialog.h"
#include "core/translation/ServerLink.h"
#include "core/translation/Wire.h"

#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>

namespace qb {

using translation::ServerLink;

bool TranslationServerDialog::parseAddress(const QString &text, QString *host, quint16 *port)
{
    const QString t = text.trimmed();
    static const QRegularExpression form(QStringLiteral("^([A-Za-z0-9][A-Za-z0-9.-]{0,252})(?::([0-9]{1,5}))?$"));
    const QRegularExpressionMatch m = form.match(t);
    if (!m.hasMatch())
        return false;
    const QString name = m.captured(1);
    static const QRegularExpression digits(QStringLiteral("^[0-9.]+$"));
    if (digits.match(name).hasMatch() && (name.count(QLatin1Char('.')) != 3 || QHostAddress(name).isNull()))
        return false;   // ("192.168.1": not finished)
    const int p = m.captured(2).isEmpty() ? translation::kServerPort : m.captured(2).toInt();
    if (p < 1 || p > 65535)
        return false;
    *host = name;
    *port = quint16(p);
    return true;
}

TranslationServerDialog::TranslationServerDialog(ServerLink *link, QWidget *parent)
    : QDialog(parent)
    , m_link(link)
{
    setObjectName(QStringLiteral("translationServerDialog"));
    setWindowTitle(tr("Translation Server"));
    setMinimumWidth(480);
    auto *l = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("A strong computer of yours can translate for this device. The program Quillbinder Translation Server runs there. "
                                "Your text goes to that computer only, always encrypted, and is not kept there."), this);
    intro->setWordWrap(true);
    l->addWidget(intro);

    m_mine = new QGroupBox(tr("Your server"), this);
    m_mine->setObjectName(QStringLiteral("tsMine"));
    auto *ml = new QVBoxLayout(m_mine);
    m_mineText = new QLabel(m_mine);
    m_mineText->setObjectName(QStringLiteral("tsMineText"));
    m_mineText->setTextFormat(Qt::PlainText);
    m_mineText->setWordWrap(true);
    ml->addWidget(m_mineText);
    m_mineState = new QLabel(m_mine);
    m_mineState->setObjectName(QStringLiteral("tsMineState"));
    m_mineState->setTextFormat(Qt::PlainText);
    m_mineState->setWordWrap(true);
    ml->addWidget(m_mineState);
    auto *mr = new QHBoxLayout;
    m_check = new QPushButton(tr("Test the Connection"), m_mine);
    m_check->setObjectName(QStringLiteral("tsCheck"));
    m_other = new QPushButton(tr("Use Another Server..."), m_mine);
    m_other->setObjectName(QStringLiteral("tsOther"));
    m_forget = new QPushButton(tr("Forget..."), m_mine);
    m_forget->setObjectName(QStringLiteral("tsForget"));
    mr->addWidget(m_check);
    mr->addWidget(m_other);
    mr->addWidget(m_forget);
    mr->addStretch(1);
    ml->addLayout(mr);
    l->addWidget(m_mine);

    m_find = new QGroupBox(tr("Connect with a server"), this);
    m_find->setObjectName(QStringLiteral("tsFind"));
    auto *fl = new QVBoxLayout(m_find);
    m_findText = new QLabel(tr("Quillbinder Translation Server must run on the strong computer. It then appears here:"), m_find);
    m_findText->setWordWrap(true);
    fl->addWidget(m_findText);
    m_list = new QListWidget(m_find);
    m_list->setObjectName(QStringLiteral("tsList"));
    m_list->setAccessibleName(tr("Servers in your network"));
    m_list->setMaximumHeight(90);
    fl->addWidget(m_list);
    auto *byHand = new QLabel(tr("If it does not appear, type in its address. The server's window shows it."), m_find);
    byHand->setWordWrap(true);
    fl->addWidget(byHand);
    auto *fr = new QHBoxLayout;
    m_address = new QLineEdit(m_find);
    m_address->setObjectName(QStringLiteral("tsAddress"));
    m_address->setAccessibleName(tr("Address of the server"));
    m_address->setPlaceholderText(QStringLiteral("192.168.1.20"));
    m_address->setInputMethodHints(Qt::ImhPreferNumbers | Qt::ImhNoPredictiveText | Qt::ImhNoAutoUppercase);
    fr->addWidget(m_address, 1);
    m_connect = new QPushButton(tr("Connect"), m_find);
    m_connect->setObjectName(QStringLiteral("tsConnect"));
    fr->addWidget(m_connect);
    fl->addLayout(fr);
    l->addWidget(m_find);

    m_waitBox = new QGroupBox(tr("Waiting for the answer"), this);
    m_waitBox->setObjectName(QStringLiteral("tsWaitBox"));
    auto *wl = new QVBoxLayout(m_waitBox);
    m_waitText = new QLabel(m_waitBox);
    m_waitText->setObjectName(QStringLiteral("tsWaitText"));
    m_waitText->setWordWrap(true);
    m_waitText->setTextFormat(Qt::PlainText);
    wl->addWidget(m_waitText);
    m_cancel = new QPushButton(tr("Cancel"), m_waitBox);
    m_cancel->setObjectName(QStringLiteral("tsCancel"));
    wl->addWidget(m_cancel, 0, Qt::AlignLeft);
    l->addWidget(m_waitBox);

    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("tsMessage"));
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    l->addWidget(m_message);
    l->addStretch(1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    l->addWidget(buttons);
    for (QPushButton *b : findChildren<QPushButton *>())
        b->setAutoDefault(false);   // (Enter in the address field connects, and presses no other button)

    connect(m_link, &ServerLink::foundChanged, this, &TranslationServerDialog::refreshFound);
    connect(m_link, &ServerLink::infoChanged, this, &TranslationServerDialog::refresh);
    connect(m_link, &ServerLink::pairingWaits, this, &TranslationServerDialog::showWaiting);
    connect(m_link, &ServerLink::pairingFinished, this, &TranslationServerDialog::ended);
    connect(m_link, &ServerLink::checked, this, [this](bool, const QString &text) {
        m_mineState->setText(text);
        m_check->setEnabled(true);
        refresh();
    });
    connect(m_check, &QPushButton::clicked, this, [this] {
        m_check->setEnabled(false);
        m_mineState->setText(tr("Connecting..."));
        m_link->check();
    });
    connect(m_other, &QPushButton::clicked, this, [this] {
        m_another = !m_another;
        refresh();
    });
    connect(m_forget, &QPushButton::clicked, this, [this] {
        QMessageBox box(QMessageBox::Question, windowTitle(),
                        tr("Forget the server %1? You can connect with it again at any time.").arg(m_link->info().name), QMessageBox::Cancel, this);
        QPushButton *yes = box.addButton(tr("Forget"), QMessageBox::DestructiveRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        QString why;
        if (box.clickedButton() == yes && !m_link->forget(&why) && !why.isEmpty())
            m_message->setText(why);
        refresh();
    });
    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *i) {
        if (i)
            m_address->setText(i->data(Qt::UserRole).toString());
    });
    connect(m_list, &QListWidget::itemActivated, m_connect, &QPushButton::click);
    connect(m_address, &QLineEdit::textChanged, this, &TranslationServerDialog::refresh);
    connect(m_address, &QLineEdit::returnPressed, m_connect, &QPushButton::click);
    connect(m_connect, &QPushButton::clicked, this, [this] {
        QString host;
        quint16 port = 0;
        if (parseAddress(m_address->text(), &host, &port))
            connectTo(host, port);
    });
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        m_link->cancelPairing();
        m_waiting = false;
        m_message->clear();
        refresh();
    });
    refresh();
    refreshFound();
    if (!m_link->info().isSet())
        m_link->startSearch();
    else
        m_check->click();   // (the window says at once whether the server is there)
}

TranslationServerDialog::~TranslationServerDialog()
{
    m_link->disconnect(this);
    m_link->stopSearch();
    m_link->cancelPairing();
}

void TranslationServerDialog::refresh()
{
    const ServerLink::Info i = m_link->info();
    const bool busy = m_link->isPairing();
    m_mine->setVisible(i.isSet() && !m_waiting);
    m_find->setVisible((!i.isSet() || m_another) && !m_waiting);
    m_waitBox->setVisible(m_waiting);
    if (i.isSet()) {
        const QString at = i.port == translation::kServerPort ? i.host : i.host + QLatin1Char(':') + QString::number(i.port);
        m_mineText->setText(i.model.isEmpty() ? tr("%1 (%2)").arg(i.name, at) : tr("%1 (%2), with %3").arg(i.name, at, i.model));
        if (m_another)
            m_link->startSearch();
    }
    m_other->setText(m_another ? tr("Keep This Server") : tr("Use Another Server..."));
    QString host;
    quint16 port = 0;
    m_connect->setEnabled(!busy && parseAddress(m_address->text(), &host, &port));
    m_address->setEnabled(!busy);
    m_list->setEnabled(!busy);
    // a longer sentence gets the room it needs (the window grows, it does not shrink while the writer looks at it)
    QTimer::singleShot(0, this, [this] {
        layout()->activate();
        if (const int h = layout()->totalHeightForWidth(width()); h > height())
            resize(width(), h);
    });
}

void TranslationServerDialog::refreshFound()
{
    const QString chosen = m_list->currentItem() ? m_list->currentItem()->data(Qt::UserRole).toString() : QString();
    const QSignalBlocker b(m_list);
    m_list->clear();
    const QList<ServerLink::Found> all = m_link->found();
    for (const ServerLink::Found &f : all) {
        const QString at = f.port == translation::kServerPort ? f.host : f.host + QLatin1Char(':') + QString::number(f.port);
        auto *i = new QListWidgetItem(tr("Translation server at %1").arg(at), m_list);
        i->setData(Qt::UserRole, at);
        if (at == chosen || (all.size() == 1 && m_address->text().isEmpty()))
            m_list->setCurrentItem(i);
    }
    // the one server there is, is chosen: "Connect" is all that is left to press
    if (all.size() == 1 && m_address->text().isEmpty())
        m_address->setText(m_list->item(0)->data(Qt::UserRole).toString());
}

void TranslationServerDialog::connectTo(const QString &host, quint16 port)
{
    m_message->setText(tr("Connecting..."));
    m_link->pair(host, port);
    refresh();
}

void TranslationServerDialog::showWaiting(const QString &server)
{
    m_waiting = true;
    m_waitText->setText(tr("%1 now asks on its screen whether this device may translate with it. Choose \"Allow\" there.").arg(server));
    m_message->clear();
    refresh();
}

void TranslationServerDialog::ended(bool paired, const QString &reason)
{
    m_waiting = false;
    if (paired) {
        m_another = false;
        m_link->stopSearch();
        m_message->setText(tr("Connected. This device can translate with the server now, and finds it by itself from now on."));
        m_mineState->setText(tr("Connecting..."));   // (the link tries the connection by itself: checked())
        m_check->setEnabled(false);
    } else if (reason == QLatin1String("MISMATCH")) {
        m_message->setText(tr("Not connected: this device was not allowed at the server, or nobody answered there."));
    } else if (reason == QLatin1String("PAIRING_BUSY")) {
        m_message->setText(tr("Not connected: the server is asking about another device just now. Try again in a moment."));
    } else if (reason == QLatin1String("PAIRING_LIMIT")) {
        m_message->setText(tr("Not connected: the server was asked too often. Try again in ten minutes."));
    } else if (reason == QLatin1String("PROTOCOL_VERSION")) {
        m_message->setText(ServerLink::sentence(reason, m_address->text()));
    } else if (reason == QLatin1String("LINK") || reason == QLatin1String("NOT_PAIRED")) {
        m_message->setText(tr("No connection with %1. Is the server switched on there, is it in the same network, and is its firewall open (step 2 in its "
                              "window)?").arg(m_address->text()));
    } else {
        m_message->setText(reason.isEmpty() ? tr("Not connected: the connection ended too early.") : tr("Not connected: %1").arg(reason));
    }
    refresh();
}

} // namespace qb
