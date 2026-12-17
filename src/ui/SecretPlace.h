#pragma once
// 0.103.0 (item 212): where this device keeps its saved secrets (the passphrases of encrypted projects, Live Sync's keys): the system's
// key store or a Quillbinder PIN, by the writer's choice (crypto::KeyStore::Place). The question when the first secret is kept, the
// choice in File > Options > Encryption, and moving what is kept from one place to the other.
#include "core/crypto/KeyStore.h"

#include <QGroupBox>
#include <QString>
#include <QStringList>

#include <functional>

class QLabel;
class QPushButton;
class QRadioButton;

namespace qb {
namespace secretplace {

// The names of the secrets that this device may keep (those of its keys and of Live Sync); a name may have nothing kept under it.
QStringList knownEntries();
// this device keeps something already (its keys, Live Sync's identity, a wallet)
bool anythingKept();
// The question, once: where to keep what is kept from now on. Nothing is asked when the writer chose before, or when this device keeps
// something already (File > Options > Encryption has the choice). False: the writer canceled (nothing is to be kept now).
bool ask(QWidget *parent);
// Moves everything to the other place and keeps it there from now on; the writer may have to open both (the key store's password, the
// PIN). False, and nothing is changed, when it did not work; *error is empty when the writer canceled.
bool change(crypto::KeyStore::Place to, QString *error, QString *note = nullptr);
// true while change() or ask() makes or opens the wallet for a PIN: its window then speaks of the PIN
bool pinWanted();
// the two places in a line each, with what speaks for and against them
QString placeLine(crypto::KeyStore::Place place);
QString placeName(crypto::KeyStore::Place place);

// what the suites put in place of the question's window: the place chosen, or false
struct Hooks {
    std::function<bool(crypto::KeyStore::Place *place)> choose;
};
Hooks &hooks();

// the choice in File > Options > Encryption: it is carried out at once
class Box : public QGroupBox
{
    Q_OBJECT
public:
    explicit Box(QWidget *parent = nullptr);
    void refresh();

signals:
    void changed();

private:
    void choose(crypto::KeyStore::Place place);
    void changePin();
    QRadioButton *m_system = nullptr;
    QRadioButton *m_pin = nullptr;
    QPushButton *m_change = nullptr;
    QLabel *m_note = nullptr;
    bool m_loading = false;
};

} // namespace secretplace
} // namespace qb
