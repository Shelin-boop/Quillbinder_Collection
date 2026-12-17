#include "ui/LiveSyncWallet.h"

#include "core/crypto/KeyStore.h"
#include "core/crypto/Passphrase.h"
#include "core/crypto/Wallet.h"
#include "core/collab/Registry.h"
#include "ui/HintLabel.h"
#include "ui/ProjectCryptoUi.h"
#include "ui/SecretPlace.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QPointer>
#include <QPushButton>
#include <QThread>
#include <QVBoxLayout>

namespace qb {
namespace livesync {

namespace qc = qb::crypto;

bool WalletPassphraseDialog::forPin() { return qc::KeyStore::place() == qc::KeyStore::Place::Pin || secretplace::pinWanted(); }

WalletPassphraseDialog::WalletPassphraseDialog(bool creating, QWidget *parent) : QDialog(parent), m_creating(creating), m_pin(forPin())
{
    setObjectName(QStringLiteral("walletDialog"));
    setWindowTitle(m_pin ? (creating ? tr("Choose a Quillbinder PIN") : tr("Quillbinder PIN"))
                   : creating ? tr("Create the Quillbinder Wallet") : tr("Unlock the Quillbinder Wallet"));
    auto *v = new QVBoxLayout(this);
    v->setSizeConstraint(QLayout::SetMinimumSize); // (0.103.0: the window grows with its sentences; until then a line of them could be cut off)
    auto *intro = new QLabel(m_pin ? (creating ? tr("Choose a PIN of at least %1 characters, with at least one letter. Quillbinder asks for it once each time you start "
                                                    "it, when it first needs a saved password or key. The PIN is saved nowhere.")
                                                     .arg(qc::passphrase::kMinimumPin)
                                               : tr("Quillbinder needs a saved password or key. Type your PIN."))
                             : creating ? tr("This device has no system key store, so Quillbinder keeps its keys in its own wallet, "
                                           "a file locked with a master passphrase. Choose the passphrase now; it is asked once "
                                           "each time you start Quillbinder. It is never stored, and nobody can recover it for "
                                           "you: if you lose it, the keys in the wallet are lost.")
                                        : tr("Type the master passphrase of the Quillbinder wallet. It is asked once each time you "
                                             "start Quillbinder."),
                             this);
    intro->setWordWrap(true);
    intro->setMinimumWidth(460); // (the window's own minimum would be replaced by the layout's)
    v->addWidget(intro);
    auto *form = new QFormLayout;
    m_one = new QLineEdit(this);
    m_one->setObjectName(QStringLiteral("walletPass"));
    m_one->setEchoMode(QLineEdit::Password);
    form->addRow(m_pin ? tr("PIN:") : tr("Passphrase:"), m_one);
    if (creating) {
        m_two = new QLineEdit(this);
        m_two->setObjectName(QStringLiteral("walletPass2"));
        m_two->setEchoMode(QLineEdit::Password);
        form->addRow(tr("Once more:"), m_two);
    }
    v->addLayout(form);
    m_strength = new QLabel(this);
    m_strength->setObjectName(QStringLiteral("walletStrength"));
    m_strength->setWordWrap(true);
    v->addWidget(m_strength);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = box->button(QDialogButtonBox::Ok);
    m_ok->setObjectName(QStringLiteral("walletOk"));
    if (m_pin && !creating) {
        auto *forgot = box->addButton(tr("Forgot PIN..."), QDialogButtonBox::ResetRole);
        forgot->setObjectName(QStringLiteral("walletForgot"));
        forgot->setAutoDefault(false);
        connect(forgot, &QPushButton::clicked, this, [this] { forget(); });
    }
    if (!creating && qc::Wallet::lastAnswerWrong())
        m_strength->setText(m_pin ? tr("That is not the PIN. Try again.") : tr("That is not the passphrase. Try again."));
    v->addWidget(box);
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_one, &QLineEdit::textChanged, this, [this] { update(); });
    if (m_two)
        connect(m_two, &QLineEdit::textChanged, this, [this] { update(); });
    update();
}

QString WalletPassphraseDialog::passphrase() const { return m_one->text(); }

// 0.103.0 (item 212): the writer does not know the PIN any more: what it locks cannot be opened; the next secret starts anew
void WalletPassphraseDialog::forget()
{
    QMessageBox box(QMessageBox::Warning, tr("Forgot PIN"),
                    tr("Without the PIN, nobody can open the saved passwords and keys. Quillbinder can start again without them: it asks for the passphrase of "
                       "your encrypted projects once more, and your other Live Sync devices have to be paired with this one again. Your projects are not "
                       "changed. Continue?"),
                    QMessageBox::NoButton, this);
    box.setObjectName(QStringLiteral("walletForgotBox"));
    auto *go = box.addButton(tr("Start Again"), QMessageBox::DestructiveRole);
    go->setObjectName(QStringLiteral("walletForgotGo"));
    box.setDefaultButton(box.addButton(QMessageBox::Cancel));
    box.exec();
    if (box.clickedButton() != go)
        return;
    QString why;
    if (!qc::Wallet::standard().discard(true, &why)) {
        m_strength->setText(why);
        return;
    }
    reject();
}

void WalletPassphraseDialog::update()
{
    if (!m_creating) {
        m_ok->setEnabled(!m_one->text().isEmpty());
        return;
    }
    if (m_one->text().isEmpty()) {
        m_strength->clear();
        m_ok->setEnabled(false);
        return;
    }
    const auto st = m_pin ? qc::passphrase::checkPin(m_one->text()) : qc::passphrase::check(m_one->text());
    if (!st.ok) {
        m_strength->setText(st.reason);
        m_ok->setEnabled(false);
    } else if (m_one->text() != m_two->text()) {
        m_strength->setText(tr("The two entries are not the same."));
        m_ok->setEnabled(false);
    } else {
        m_strength->setText(m_pin ? tr("This PIN is accepted.") : tr("This passphrase is accepted."));
        m_ok->setEnabled(true);
    }
}

namespace {

bool askOnMainThread(bool creating, QString *passphrase)
{
    if (!QCoreApplication::instance() || !qobject_cast<QApplication *>(QCoreApplication::instance()))
        return false; // no windows: the wallet stays locked
    // 0.103.0: one window at a time (what else needs the wallet meanwhile waits for the same answer), and whoever canceled is not asked
    // by the next one at once
    static QPointer<WalletPassphraseDialog> open;
    static QElapsedTimer canceled;
    if (open) {
        QPointer<WalletPassphraseDialog> d = open;
        QEventLoop wait;
        QObject::connect(d, &QDialog::finished, &wait, &QEventLoop::quit);
        QObject::connect(d, &QObject::destroyed, &wait, &QEventLoop::quit);
        wait.exec();
        if (!d || d->result() != QDialog::Accepted)
            return false;
        *passphrase = d->passphrase();
        return true;
    }
    if (canceled.isValid() && canceled.elapsed() < 2000 && !secretplace::pinWanted())
        return false;
    QWidget *over = QApplication::activeModalWidget();
    WalletPassphraseDialog d(creating, over ? over : QApplication::activeWindow());
    open = &d;
    if (d.exec() != QDialog::Accepted) {
        canceled.start();
        return false;
    }
    canceled.invalidate();
    *passphrase = d.passphrase();
    return true;
}

} // namespace

void installWalletDialogs()
{
    if (qc::Wallet::hasUnlockHandler())
        return;
    qc::Wallet::setUnlockHandler([](bool creating, QString *passphrase) -> bool {
        if (QThread::currentThread() == QCoreApplication::instance()->thread())
            return askOnMainThread(creating, passphrase);
        bool ok = false;
        QMetaObject::invokeMethod(
            QCoreApplication::instance(), [&] { ok = askOnMainThread(creating, passphrase); }, Qt::BlockingQueuedConnection);
        return ok;
    });
}

void unlockSharedProjects(const QString &dataDir)
{
    if (!QFileInfo::exists(dataDir + QStringLiteral("/registry.json")))
        return;
    const collab::Registry reg(dataDir);
    for (const collab::RegistryEntry &e : reg.entries())
        if (!e.stopped && QFileInfo(e.folder).isDir())
            ui::unlockForFolder(nullptr, e.folder, QCoreApplication::translate("LiveSyncWallet", "Live Sync"));
}

QString keyPlaceText()
{
    return keyPlaceTextFor(qc::KeyStore::system().name(), qc::Wallet::standard().exists(), qc::Wallet::available());
}

QString keyPlaceTextFor(const QString &name, bool walletExists, bool walletAvailable)
{
    const bool wallet = name == QCoreApplication::translate("qb::crypto", "The Quillbinder wallet") || name == QLatin1String("no key store")
                        || name == QCoreApplication::translate("qb::crypto", "no key store");
    if (name == QCoreApplication::translate("qb::crypto", "Quillbinder PIN"))
        return QCoreApplication::translate("LiveSyncWallet", "Keys are kept in a file in the program's data folder, locked with your Quillbinder PIN "
                                                             "(File > Options > Encryption).");
    if (wallet) {
        if (!walletAvailable)
            return QCoreApplication::translate("LiveSyncWallet", "This device has no place to keep keys: the system has no key store and this build has no wallet.");
        return QCoreApplication::translate("LiveSyncWallet", "Keys are kept in the Quillbinder wallet: a file in the program's data folder, "
                                                             "locked with a master passphrase that is asked once each time you start Quillbinder.");
    }
    QString text = QCoreApplication::translate("LiveSyncWallet", "Keys are kept in the system's key store (%1); where a device has none, "
                                                                 "Quillbinder keeps them in its own wallet, locked with a master passphrase.")
                       .arg(name);
    if (walletExists)
        text += QLatin1Char(' ') + QCoreApplication::translate("LiveSyncWallet", "This device has a wallet already.");
    return text;
}

} // namespace livesync
} // namespace qb
