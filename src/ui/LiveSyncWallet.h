#pragma once
// The Quillbinder wallet's passphrase dialogs (0.99.0, Live Sync): the key store's fallback where the system has no
// store. Creating asks for a new master passphrase twice and checks its strength as the key wizard does; unlocking asks
// once per program session. The dialogs are set through Wallet::setUnlockHandler (installWalletDialogs()).
#include <QDialog>
#include <QString>

class QLabel;
class QLineEdit;
class QPushButton;

namespace qb {
namespace livesync {

class WalletPassphraseDialog : public QDialog
{
    Q_OBJECT
public:
    // creating: a new wallet (the passphrase twice, with the check); else the existing wallet is unlocked
    explicit WalletPassphraseDialog(bool creating, QWidget *parent = nullptr);
    QString passphrase() const;
    bool creating() const { return m_creating; }
    // 0.103.0 (item 212): the wallet under a PIN of the writer's (else: the wallet of a device without a key store, under a passphrase)
    static bool forPin();

private:
    void update();
    void forget();
    bool m_creating;
    bool m_pin;
    QLineEdit *m_one = nullptr;
    QLineEdit *m_two = nullptr;
    QLabel *m_strength = nullptr;
    QPushButton *m_ok = nullptr;
};

// sets Wallet::setUnlockHandler to the dialogs above (when no handler is set yet; the call is safe more than once). A
// call from another thread than the program's main one waits for the dialog on the main thread.
void installWalletDialogs();

// 0.99.0 (AU-16): before the service starts (in the program or as a process of its own): the passphrase of every encrypted
// project of the registry in `dataDir` that is not kept in a key store is asked for now, with the box of the project's opening
void unlockSharedProjects(const QString &dataDir);

// the line for the Live Sync and the Encryption pages: where this device keeps its keys (the system's key store or the
// Quillbinder wallet). Does not ask the key store for anything (no dialog of KWallet).
QString keyPlaceText();
// the same for a given store name (what KeyStore::name() says) and whether the wallet file exists (for the suites)
QString keyPlaceTextFor(const QString &storeName, bool walletExists, bool walletAvailable);

} // namespace livesync
} // namespace qb
