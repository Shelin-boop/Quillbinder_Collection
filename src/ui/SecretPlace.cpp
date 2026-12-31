// Where this device keeps its saved secrets: see SecretPlace.h.
#include "ui/SecretPlace.h"

#include "core/TestSwitches.h"
#include "core/WanEngine.h"
#include "core/collab/Registry.h"
#include "core/collab/WanNode.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/Passphrase.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Wallet.h"
#include "core/translation/ServerLink.h"
#include "ui/HintLabel.h"
#include "ui/LiveSyncControl.h"

#include <QButtonGroup>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QVBoxLayout>

#include <mutex>

namespace qb {
namespace secretplace {

using crypto::KeyStore;
using crypto::Wallet;
using Place = crypto::KeyStore::Place;

static QString say(const char *text) { return QCoreApplication::translate("SecretPlace", text); }

namespace {
int wantedDepth = 0;
// while it lives the wallet's window speaks of the PIN
struct PinWanted {
    PinWanted() { ++wantedDepth; }
    ~PinWanted() { --wantedDepth; }
};
} // namespace

bool pinWanted() { return wantedDepth > 0; }

Hooks &hooks()
{
    static Hooks h;
    return h;
}

QString placeName(Place place)
{
    return place == Place::Pin ? say(QT_TRANSLATE_NOOP("SecretPlace", "A Quillbinder PIN")) : say(QT_TRANSLATE_NOOP("SecretPlace", "The system's key store (%1)")).arg(KeyStore::at(Place::System).name());
}

QString placeLine(Place place)
{
    return place == Place::Pin ? say(QT_TRANSLATE_NOOP("SecretPlace", "Works without your system's key store. If you forget it, you have to set up your saved secrets again."))
                               : say(QT_TRANSLATE_NOOP("SecretPlace", "Can open with your login, so you type nothing extra. If it is locked, your system asks for its password in its own window."));
}

QStringList knownEntries()
{
    QStringList l = {collab::net::DeviceIdentity::keyEntry(), wan::keyEntry(), translation::ServerLink::deviceKeyEntry()};
    // the sync servers' secrets: the program's server, every server whose fingerprint or login is kept, the projects' own
    QStringList hosts = {livesync::prefWanServer().toLower()};
    QSettings s;
    hosts << s.value(QStringLiteral("livesync/wanPins")).toMap().keys() << s.value(QStringLiteral("livesync/wanUsers")).toMap().keys();
    const QString dir = collab::net::DeviceIdentity::standardDir();
    if (QFileInfo::exists(dir + QStringLiteral("/registry.json"))) {
        const collab::Registry reg(dir);
        for (const collab::RegistryEntry &e : reg.entries())
            hosts << e.wanHost.toLower();
    }
    for (const QString &h : std::as_const(hosts))
        if (!h.trimmed().isEmpty())
            l << livesync::wanSecretEntry(collab::cleanServerHost(h)) << livesync::wanSecretEntry(h);
    // the passphrases of the keys on this device
    {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        for (const crypto::KeyInfo &k : crypto::KeyRing::device().keys())
            if (k.secret)
                l << KeyStore::passphraseEntry(k.fingerprint);
    }
    const QString mine = crypto::keyfolder::roles().mine;
    if (!mine.isEmpty())
        l << KeyStore::passphraseEntry(mine);
    // 0.113.0: this device's own key, which opens the encrypted projects
    if (const QString own = crypto::projectkeys::deviceKey().fingerprint; !own.isEmpty())
        l << KeyStore::passphraseEntry(own);
    l.removeDuplicates();
    return l;
}

bool anythingKept()
{
    if (Wallet::standard().exists() || QFileInfo::exists(collab::net::DeviceIdentity::standardDir() + QStringLiteral("/device.json")))
        return true;
    if (!crypto::projectkeys::deviceKey().fingerprint.isEmpty())
        return true;
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    for (const crypto::KeyInfo &k : crypto::KeyRing::device().keys())
        if (k.secret)
            return true;
    return false;
}

namespace {
// the window of the question: false when it was canceled
bool choosePlace(QWidget *parent, Place *place)
{
    if (hooks().choose)
        return hooks().choose(place);
    QDialog dlg(parent);
    dlg.setObjectName(QStringLiteral("secretPlaceDialog"));
    dlg.setWindowTitle(say(QT_TRANSLATE_NOOP("SecretPlace", "Where to Keep Passwords and Keys")));
    auto *v = new QVBoxLayout(&dlg);
    auto *intro = new QLabel(say(QT_TRANSLATE_NOOP("SecretPlace", "Quillbinder keeps passwords and keys on this device, so that you do not type them again each time. Choose the place; you can "
                                 "change it later in File > Options > Encryption.")),
                             &dlg);
    intro->setWordWrap(true);
    v->addWidget(intro);
    QRadioButton *buttons[2];
    int i = 0;
    for (Place p : {Place::System, Place::Pin}) {
        auto *b = new QRadioButton(placeName(p), &dlg);
        b->setObjectName(p == Place::Pin ? QStringLiteral("placePin") : QStringLiteral("placeSystem"));
        auto *line = new QLabel(placeLine(p), &dlg);
        line->setWordWrap(true);
        line->setContentsMargins(22, 0, 0, 6);
        hintlabel::style(line);
        v->addWidget(b);
        v->addWidget(line);
        buttons[i++] = b;
    }
    buttons[0]->setChecked(true);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    v->addWidget(box);
    dlg.setMinimumWidth(460);
    if (dlg.exec() != QDialog::Accepted)
        return false;
    *place = buttons[1]->isChecked() ? Place::Pin : Place::System;
    return true;
}
} // namespace

bool ask(QWidget *parent)
{
    if (KeyStore::placeChosen() || !Wallet::available())
        return true;
    // (a suite is asked only when it says so; rc8, item 278: the system test's real program, when it says so with QB_TEST_ASK_PLACE)
    if (!hooks().choose && !QB_TEST_ENV_SET("QB_TEST_ASK_PLACE") && (QB_TEST_ENV_SET("QB_NO_DIALOGS") || QB_TEST_ENV_SET("QB_TEST_KEYSTORE")))
        return true;
    if (anythingKept())
        return true;
    for (;;) {
        Place place = Place::System;
        if (!choosePlace(parent, &place))
            return false;
        if (place == Place::System) {
            KeyStore::setPlace(Place::System);
            return true;
        }
        PinWanted pin;
        QString error;
        if (Wallet::standard().ensureUnlocked(&error) == Wallet::Result::Ok) { // (the PIN is chosen now)
            KeyStore::setPlace(Place::Pin);
            return true;
        }
        if (hooks().choose)
            return false;
        // (canceled: the question once more)
    }
}

bool change(Place to, QString *error, QString *note)
{
    if (error)
        error->clear();
    if (KeyStore::place() == to) {
        KeyStore::setPlace(to);
        return true;
    }
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    Wallet &wallet = Wallet::standard();
    if (!Wallet::available())
        return fail(say(QT_TRANSLATE_NOOP("SecretPlace", "This build of Quillbinder cannot keep secrets under a PIN.")));
    KeyStore &system = KeyStore::at(Place::System), &pin = KeyStore::at(Place::Pin);
    PinWanted wanted;
    QString why;
    if (to == Place::Pin) {
        const bool had = wallet.exists();
        const Wallet::Result r = wallet.ensureUnlocked(&why);
        if (r == Wallet::Result::Locked)
            return fail(QString()); // (canceled)
        if (r != Wallet::Result::Ok)
            return fail(why);
        QStringList moved;
        if (!KeyStore::moveSecrets(system, pin, knownEntries(), &moved, &why)) {
            if (!had)
                wallet.discard(false);
            return fail(why);
        }
        KeyStore::setPlace(Place::Pin);
        QStringList left;
        for (const QString &n : std::as_const(moved)) {
            const KeyStore::Status st = system.remove(n);
            if (st != KeyStore::Status::Ok && st != KeyStore::Status::NotFound)
                left << n;
        }
        if (!left.isEmpty() && note)
            *note = say(QT_TRANSLATE_NOOP("SecretPlace", "The system's key store still holds a copy of what was moved. You can delete it there: the entries under \"%1\".")).arg(KeyStore::service());
        return true;
    }
    // back to the system's key store: it must be there
    QByteArray nothing;
    const KeyStore::Status probe = system.read(QStringLiteral("Quillbinder key store check"), &nothing, &why);
    if (probe == KeyStore::Status::NoBackend)
        return fail(say(QT_TRANSLATE_NOOP("SecretPlace", "This system has no key store that Quillbinder can use, so the PIN stays.")));
    if (probe != KeyStore::Status::Ok && probe != KeyStore::Status::NotFound)
        return fail(why.isEmpty() ? say(QT_TRANSLATE_NOOP("SecretPlace", "The system's key store could not be opened, so the PIN stays.")) : why);
    if (wallet.exists()) {
        const Wallet::Result r = wallet.ensureUnlocked(&why);
        if (r == Wallet::Result::Locked)
            return fail(QString());
        if (r != Wallet::Result::Ok)
            return fail(why);
        if (!KeyStore::moveSecrets(pin, system, wallet.entries(), nullptr, &why))
            return fail(why);
    }
    KeyStore::setPlace(Place::System);
    if (!wallet.discard(false, &why) && note)
        *note = why;
    return true;
}

// ---------------------------------------------------------------- the choice in the options

Box::Box(QWidget *parent) : QGroupBox(tr("Where This Device Keeps Passwords and Keys"), parent)
{
    setObjectName(QStringLiteral("secretPlaceBox"));
    auto *v = new QVBoxLayout(this);
    auto *group = new QButtonGroup(this);
    auto add = [&](Place p, const char *name) {
        auto *b = new QRadioButton(placeName(p), this);
        b->setObjectName(QLatin1String(name));
        group->addButton(b);
        v->addWidget(b);
        QString text = placeLine(p);
        if (const qsizetype cut = text.indexOf(QLatin1String(". ")); cut > 0)
            text[cut + 1] = QLatin1Char('\n'); // (a line each: the pages of the options have short ones)
        auto *line = new QLabel(text, this);
        line->setWordWrap(true);
        line->setContentsMargins(22, 0, 0, 4);
        hintlabel::style(line);
        line->setProperty("qbGuide", true); // (it must be read before the choice, also where it is long)
        v->addWidget(line);
        return b;
    };
    m_system = add(Place::System, "secretPlaceSystem");
    m_pin = add(Place::Pin, "secretPlacePin");
    auto *row = new QHBoxLayout;
    m_change = new QPushButton(tr("Change PIN..."), this);
    m_change->setObjectName(QStringLiteral("secretPlaceChangePin"));
    row->addWidget(m_change);
    row->addStretch(1);
    v->addLayout(row);
    m_note = new QLabel(this);
    m_note->setObjectName(QStringLiteral("secretPlaceNote"));
    m_note->setWordWrap(true);
    m_note->hide();
    v->addWidget(m_note);
    connect(m_system, &QRadioButton::clicked, this, [this] { choose(Place::System); });
    connect(m_pin, &QRadioButton::clicked, this, [this] { choose(Place::Pin); });
    connect(m_change, &QPushButton::clicked, this, [this] { changePin(); });
    refresh();
}

void Box::refresh()
{
    m_loading = true;
    const bool pin = KeyStore::place() == Place::Pin;
    m_pin->setChecked(pin);
    m_system->setChecked(!pin);
    m_pin->setEnabled(Wallet::available());
    m_change->setEnabled(pin && Wallet::standard().exists());
    m_loading = false;
}

void Box::choose(Place place)
{
    if (m_loading || KeyStore::place() == place)
        return;
    setEnabled(false);
    QString error, note;
    const bool ok = change(place, &error, &note);
    setEnabled(true);
    m_note->setText(ok ? (note.isEmpty() ? (place == Place::Pin ? tr("Your saved passwords and keys are kept under the PIN now.")
                                                                : tr("Your saved passwords and keys are kept in the system's key store now."))
                                         : note)
                       : error);
    m_note->setVisible(!m_note->text().isEmpty());
    refresh();
    emit changed();
}

void Box::changePin()
{
    Wallet &wallet = Wallet::standard();
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("changePinDialog"));
    dlg.setWindowTitle(tr("Change PIN"));
    auto *v = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout;
    QLineEdit *edit[3];
    const QString labels[3] = {tr("PIN until now:"), tr("New PIN:"), tr("Once more:")};
    const char *names[3] = {"pinOld", "pinNew", "pinNew2"};
    for (int i = 0; i < 3; ++i) {
        edit[i] = new QLineEdit(&dlg);
        edit[i]->setObjectName(QLatin1String(names[i]));
        edit[i]->setEchoMode(QLineEdit::Password);
        form->addRow(labels[i], edit[i]);
    }
    v->addLayout(form);
    auto *line = new QLabel(&dlg);
    line->setObjectName(QStringLiteral("pinLine"));
    line->setWordWrap(true);
    v->addWidget(line);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    v->addWidget(box);
    auto check = [&] {
        const auto st = crypto::passphrase::checkPin(edit[1]->text());
        QString text;
        if (!edit[1]->text().isEmpty() && !st.ok)
            text = st.reason;
        else if (!edit[2]->text().isEmpty() && edit[1]->text() != edit[2]->text())
            text = tr("The two entries are not the same.");
        line->setText(text);
        box->button(QDialogButtonBox::Ok)->setEnabled(!edit[0]->text().isEmpty() && st.ok && edit[1]->text() == edit[2]->text());
    };
    for (QLineEdit *e : edit)
        connect(e, &QLineEdit::textChanged, &dlg, check);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(box, &QDialogButtonBox::accepted, &dlg, [&] {
        QString why;
        Wallet::Result r = wallet.isUnlocked() ? Wallet::Result::Ok : wallet.unlock(edit[0]->text(), &why);
        if (r == Wallet::Result::Ok)
            r = wallet.changePassphrase(edit[0]->text(), edit[1]->text(), &why);
        if (r == Wallet::Result::Ok) {
            dlg.accept();
            return;
        }
        line->setText(r == Wallet::Result::WrongPassphrase ? tr("That is not the PIN.") : why);
        edit[0]->selectAll();
        edit[0]->setFocus();
    });
    check();
    dlg.setMinimumWidth(380);
    if (dlg.exec() == QDialog::Accepted) {
        m_note->setText(tr("The PIN is changed."));
        m_note->show();
    }
    refresh();
}

} // namespace secretplace
} // namespace qb
