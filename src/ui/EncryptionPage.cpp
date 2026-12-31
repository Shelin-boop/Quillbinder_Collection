#include "ui/EncryptionPage.h"

#include "core/Backup.h"
#include "core/OldVersion.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/Passphrase.h"
#include "core/crypto/Wallet.h"
#include "core/crypto/Vault.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/ProjectSwitches.h"
#include "ui/AboutDialog.h"
#include "ui/AppSettings.h"
#include "ui/HintLabel.h"
#include "ui/LiveSyncWallet.h"
#include "ui/RecoverySheet.h"
#include "ui/SecretPlace.h"

#include <QApplication>
#include <QCheckBox>
#include <QPointer>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QRandomGenerator>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace qb {

namespace qc = qb::crypto;
namespace kf = qb::crypto::keyfolder;
namespace pk = qb::crypto::projectkeys;

namespace encui {

Hooks &hooks()
{
    static Hooks h;
    return h;
}

QStringList projectFolders()
{
    QStringList out = AppSettings::instance().recentProjects;
    if (qc::projectSwitches().projectFolders)
        out << qc::projectSwitches().projectFolders();
    return out;
}

QString backupFolder()
{
    const QString d = AppSettings::instance().backupDir;
    return d.isEmpty() ? backup::defaultDirectory() : d;
}

QString rememberPassphrase(const QString &fingerprint, const QByteArray &passphrase)
{
    QString err;
    const auto st = qc::KeyStore::system().write(qc::KeyStore::passphraseEntry(fingerprint), passphrase, &err);
    if (st != qc::KeyStore::Status::Ok && qc::KeyStore::place() == qc::KeyStore::Place::Pin)
        return QCoreApplication::translate("EncryptionPage", "The passphrase was not kept, because the PIN was not given. It is asked for once in each session.");
    switch (st) {
    case qc::KeyStore::Status::Ok: return QString();
    case qc::KeyStore::Status::NoBackend:
        return QCoreApplication::translate("EncryptionPage", "This system has no key store, so the passphrase is asked for once in each session.");
    case qc::KeyStore::Status::Denied:
        return QCoreApplication::translate("EncryptionPage", "The system's key store refused to keep the passphrase, so it is asked for once in each session.");
    default:
        return QCoreApplication::translate("EncryptionPage", "The passphrase could not be confirmed as kept in the system's key store, so it is asked for once in each session.");
    }
}

namespace {

QString pickFolderDialog(QWidget *parent, const QString &title)
{
    if (hooks().pickFolder)
        return hooks().pickFolder(parent, title);
    return QFileDialog::getExistingDirectory(parent, title);
}

void notifyBox(QWidget *parent, const QString &title, const QString &text, bool warning)
{
    if (hooks().notify) {
        hooks().notify(parent, title, text, warning);
        return;
    }
    if (warning)
        QMessageBox::warning(parent, title, text);
    else
        QMessageBox::information(parent, title, text);
}

bool confirmBox(QWidget *parent, const QString &title, const QString &text)
{
    if (hooks().confirm)
        return hooks().confirm(parent, title, text);
    return QMessageBox::question(parent, title, text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

Hooks::Answer askPassphraseBox(QWidget *parent, const QString &title, const QString &text)
{
    if (hooks().askPassphrase)
        return hooks().askPassphrase(parent, title, text);
    Hooks::Answer a;
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    auto *v = new QVBoxLayout(&dlg);
    auto *l = new QLabel(text, &dlg);
    l->setWordWrap(true);
    v->addWidget(l);
    auto *edit = new QLineEdit(&dlg);
    edit->setEchoMode(QLineEdit::Password);
    edit->setObjectName(QStringLiteral("encPassphrase"));
    v->addWidget(edit);
    auto *remember = new QCheckBox(QCoreApplication::translate("EncryptionPage", "Remember the passphrase on this device"), &dlg);
    remember->setChecked(true);
    v->addWidget(remember);
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    v->addWidget(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() == QDialog::Accepted) {
        a.ok = true;
        a.passphrase = edit->text();
        a.remember = remember->isChecked();
    }
    return a;
}

// a page that asks the wizard through functions (no Q_OBJECT needed)
class FnPage : public QWizardPage
{
public:
    std::function<bool()> complete;
    std::function<bool()> validate;
    std::function<void()> init;
    bool isComplete() const override { return complete ? complete() : true; }
    bool validatePage() override { return validate ? validate() : true; }
    void initializePage() override
    {
        if (init)
            init();
    }
    using QWizardPage::setCommitPage;
};

QString T(const char *s) { return QCoreApplication::translate("KeyWizard", s); }

QLabel *wrapLabel(const QString &text, QWidget *parent, const QString &name = QString())
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    if (!name.isEmpty())
        l->setObjectName(name);
    return l;
}

QFont bigFont(const QWidget *w)
{
    QFont f = w->font();
    f.setPointSizeF(f.pointSizeF() * 1.5);
    f.setBold(true);
    return f;
}

} // namespace
} // namespace encui

using encui::hooks;
using encui::T;

// ===================================================================================================== the wizard

KeyWizard::KeyWizard(QWidget *parent) : QWizard(parent)
{
    setObjectName(QStringLiteral("keyWizard"));
    setWindowTitle(tr("Create Keys"));
    setWizardStyle(QWizard::ModernStyle);
    setOption(QWizard::NoCancelButtonOnLastPage, false);
    m_date = hooks().today ? hooks().today() : QDate::currentDate();
    setPage(PassphrasePage, makePassphrasePage());
    setPage(PlacePage, makePlacePage());
    setPage(RecoveryPage, makeRecoveryPage());
    setPage(CheckPage, makeCheckPage());
    setPage(CopyPage, makeCopyPage());
    setButtonText(QWizard::CommitButton, tr("Make Keys"));
    resize(640, 480);
}

KeyWizard::~KeyWizard()
{
    qb::crypto::wipe(m_myPass);
    qb::crypto::wipe(m_recPass);
    m_recoveryText.fill(QLatin1Char(' '));
}

QString KeyWizard::chosenPassphrase() const
{
    if (auto *own = findChild<QRadioButton *>(QStringLiteral("wizUseOwn")); own && own->isChecked())
        return findChild<QLineEdit *>(QStringLiteral("wizOwn"))->text();
    return findChild<QLabel *>(QStringLiteral("wizWords"))->text();
}

void KeyWizard::newProposal()
{
    findChild<QLabel *>(QStringLiteral("wizWords"))->setText(qc::passphrase::generate(6));
}

QWizardPage *KeyWizard::makePassphrasePage()
{
    auto *p = new encui::FnPage;
    p->setTitle(tr("Your passphrase"));
    p->setSubTitle(tr("The passphrase locks your key. Quillbinder can remember it on this device, so you type it once on each "
                      "other device."));
    auto *v = new QVBoxLayout(p);
    auto *prop = new QRadioButton(tr("Use these six random words (the safest choice and easy to type):"), p);
    prop->setObjectName(QStringLiteral("wizUseProposed"));
    prop->setChecked(true);
    v->addWidget(prop);
    auto *words = new QLabel(p);
    words->setObjectName(QStringLiteral("wizWords"));
    words->setProperty("qbSecret", true); // (Android: mobile::keepOutOfPictures)
    words->setFont(encui::bigFont(p));
    words->setWordWrap(true);
    words->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(words);
    auto *other = new QPushButton(tr("Other words"), p);
    other->setObjectName(QStringLiteral("wizNewWords"));
    auto *row = new QHBoxLayout;
    row->addWidget(other);
    row->addStretch(1);
    v->addLayout(row);
    auto *own = new QRadioButton(tr("Use a passphrase of my own:"), p);
    own->setObjectName(QStringLiteral("wizUseOwn"));
    v->addWidget(own);
    auto *form = new QFormLayout;
    auto *own1 = new QLineEdit(p);
    own1->setObjectName(QStringLiteral("wizOwn"));
    own1->setEchoMode(QLineEdit::Password);
    auto *own2 = new QLineEdit(p);
    own2->setObjectName(QStringLiteral("wizOwn2"));
    own2->setEchoMode(QLineEdit::Password);
    form->addRow(tr("Passphrase:"), own1);
    form->addRow(tr("Once more:"), own2);
    v->addLayout(form);
    v->addWidget(encui::wrapLabel(QString(), p, QStringLiteral("wizStrength")));
    auto *remember = new QCheckBox(tr("Remember the passphrase on this device"), p);
    remember->setObjectName(QStringLiteral("wizRemember"));
    remember->setChecked(true);
    v->addWidget(remember);
    const auto existing = kf::roles();
    if (!existing.mine.isEmpty())
        v->addWidget(encui::wrapLabel(tr("This device already has keys. New keys cannot open files that were locked for the old ones; "
                                         "keep the old key folder."),
                                      p, QStringLiteral("wizExisting")));
    v->addStretch(1);
    words->setText(qc::passphrase::generate(6));
    own1->setEnabled(false);
    own2->setEnabled(false);
    auto update = [this, p, prop, own1, own2]() {
        own1->setEnabled(!prop->isChecked());
        own2->setEnabled(!prop->isChecked());
        auto *s = findChild<QLabel *>(QStringLiteral("wizStrength"));
        if (prop->isChecked()) {
            s->clear();
        } else if (own1->text().isEmpty()) {
            s->clear();
        } else {
            const auto st = qc::passphrase::check(own1->text());
            if (!st.ok)
                s->setText(st.reason);
            else if (own1->text() != own2->text())
                s->setText(tr("The two entries are not the same."));
            else
                s->setText(tr("This passphrase is accepted."));
        }
        emit p->completeChanged();
    };
    connect(prop, &QRadioButton::toggled, this, update);
    connect(own1, &QLineEdit::textChanged, this, update);
    connect(own2, &QLineEdit::textChanged, this, update);
    connect(other, &QPushButton::clicked, this, [this] { newProposal(); });
    p->complete = [prop, own1, own2]() {
        if (prop->isChecked())
            return true;
        return qc::passphrase::check(own1->text()).ok && own1->text() == own2->text();
    };
    p->validate = [this]() {
        m_myPass = chosenPassphrase().toUtf8();
        return true;
    };
    return p;
}

void KeyWizard::updatePlaceMessage()
{
    auto *edit = findChild<QLineEdit *>(QStringLiteral("wizFolder"));
    auto *msg = findChild<QLabel *>(QStringLiteral("wizPlaceMessage"));
    if (!edit || !msg)
        return;
    const QString why = edit->text().trimmed().isEmpty()
                            ? QString()
                            : qb::crypto::keyfolder::refusedPlace(edit->text(), encui::projectFolders(), encui::backupFolder());
    msg->setText(why);
    if (auto *page = qobject_cast<QWizardPage *>(edit->parentWidget()))
        emit page->completeChanged();
}

QWizardPage *KeyWizard::makePlacePage()
{
    auto *p = new encui::FnPage;
    p->setTitle(tr("Where to keep the keys"));
    p->setSubTitle(tr("Quillbinder writes the folder \"%1\" there. A USB stick is best; project, backup and sync folders are "
                      "refused.")
                       .arg(kf::folderName(m_date)));
    p->setCommitPage(true);
    auto *v = new QVBoxLayout(p);
    auto *row = new QHBoxLayout;
    auto *edit = new QLineEdit(p);
    edit->setObjectName(QStringLiteral("wizFolder"));
    auto *choose = new QPushButton(tr("Choose..."), p);
    choose->setObjectName(QStringLiteral("wizChoose"));
    row->addWidget(edit, 1);
    row->addWidget(choose);
    v->addLayout(row);
    auto *msg = encui::wrapLabel(QString(), p, QStringLiteral("wizPlaceMessage"));
    msg->setStyleSheet(QStringLiteral("color: #b00020;"));
    v->addWidget(msg);
    v->addWidget(encui::wrapLabel(tr("When you press Next, your key and the recovery key are made. This takes a few seconds."), p));
    v->addStretch(1);
    connect(edit, &QLineEdit::textChanged, this, [this] { updatePlaceMessage(); });
    connect(choose, &QPushButton::clicked, this, [this, edit] {
        const QString d = encui::pickFolderDialog(this, tr("Folder for the keys"));
        if (!d.isEmpty())
            edit->setText(d);
    });
    p->complete = [edit]() {
        return !edit->text().trimmed().isEmpty()
               && kf::refusedPlace(edit->text(), encui::projectFolders(), encui::backupFolder()).isEmpty();
    };
    p->validate = [this]() { return makeKeysAndFolder(); };
    return p;
}

bool KeyWizard::makeKeysAndFolder()
{
    auto *edit = findChild<QLineEdit *>(QStringLiteral("wizFolder"));
    auto *msg = findChild<QLabel *>(QStringLiteral("wizPlaceMessage"));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_recoveryText = qc::passphrase::generate(6);
    m_recPass = m_recoveryText.toUtf8();
    const auto made = kf::makeKeys(m_ring, m_myPass, m_recPass);
    if (made.mine.isEmpty()) {
        QApplication::restoreOverrideCursor();
        msg->setText(made.error.isEmpty() ? tr("The keys could not be made.") : made.error);
        return false;
    }
    m_keys.mine = made.mine;
    m_keys.recovery = made.recovery;
    const auto w = kf::writeFolder(m_ring, m_keys, edit->text().trimmed(), m_date, true);
    QApplication::restoreOverrideCursor();
    if (!w.ok) {
        msg->setText(w.error);
        return false;
    }
    m_folder = w.folder;
    return true;
}

QWizardPage *KeyWizard::makeRecoveryPage()
{
    auto *p = new encui::FnPage;
    p->setTitle(tr("The recovery passphrase"));
    p->setSubTitle(tr("Write these six words on paper now. They are shown only this once and are saved nowhere, not even in "
                      "the key folder."));
    auto *v = new QVBoxLayout(p);
    auto *words = new QLabel(p);
    words->setObjectName(QStringLiteral("wizRecoveryWords"));
    words->setProperty("qbSecret", true);
    words->setFont(encui::bigFont(p));
    words->setWordWrap(true);
    words->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(words);
    v->addWidget(encui::wrapLabel(tr("The recovery key opens your files if you lose your own key or forget its passphrase. Keep "
                                     "the paper in another place than the USB stick: the stick alone or the paper alone opens "
                                     "nothing. If both are lost, your text is gone for good."),
                                  p));
    auto *written = new QCheckBox(tr("I have written the six words on paper"), p);
    written->setObjectName(QStringLiteral("wizWritten"));
    v->addWidget(written);
    v->addStretch(1);
    connect(written, &QCheckBox::toggled, p, &QWizardPage::completeChanged);
    p->complete = [written]() { return written->isChecked(); };
    p->init = [this, words]() {
        words->setText(m_recoveryText);
        if (hooks().recoveryShown)
            hooks().recoveryShown(m_recoveryText);
    };
    return p;
}

QWizardPage *KeyWizard::makeCheckPage()
{
    auto *p = new encui::FnPage;
    p->setTitle(tr("The check"));
    p->setSubTitle(tr("Type two of the recovery words from your paper. Quillbinder reads the written files back and opens a test "
                      "file with each key."));
    auto *v = new QVBoxLayout(p);
    auto *form = new QFormLayout;
    auto *a = new QLineEdit(p);
    a->setObjectName(QStringLiteral("wizWord1"));
    auto *b = new QLineEdit(p);
    b->setObjectName(QStringLiteral("wizWord2"));
    a->setProperty("qbSecret", true);
    b->setProperty("qbSecret", true);
    auto *la = new QLabel(p);
    la->setObjectName(QStringLiteral("wizWord1Label"));
    auto *lb = new QLabel(p);
    lb->setObjectName(QStringLiteral("wizWord2Label"));
    form->addRow(la, a);
    form->addRow(lb, b);
    v->addLayout(form);
    auto *result = encui::wrapLabel(QString(), p, QStringLiteral("wizCheckResult"));
    v->addWidget(result);
    v->addStretch(1);
    connect(a, &QLineEdit::textChanged, p, &QWizardPage::completeChanged);
    connect(b, &QLineEdit::textChanged, p, &QWizardPage::completeChanged);
    p->init = [this]() { runCheck(); };
    p->complete = [this, a, b]() {
        const QStringList w = m_recoveryText.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (!m_checkOk || w.size() < 6)
            return false;
        return a->text().trimmed().compare(w.at(m_askA), Qt::CaseInsensitive) == 0
               && b->text().trimmed().compare(w.at(m_askB), Qt::CaseInsensitive) == 0;
    };
    p->validate = [this]() { return commitToDevice(); };
    return p;
}

void KeyWizard::runCheck()
{
    m_askA = int(QRandomGenerator::system()->bounded(3));      // word 1 to 3
    m_askB = 3 + int(QRandomGenerator::system()->bounded(3));  // word 4 to 6
    findChild<QLabel *>(QStringLiteral("wizWord1Label"))->setText(tr("Word %1:").arg(m_askA + 1));
    findChild<QLabel *>(QStringLiteral("wizWord2Label"))->setText(tr("Word %1:").arg(m_askB + 1));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto r = kf::checkFolder(m_folder, m_myPass, m_recPass);
    QApplication::restoreOverrideCursor();
    m_checkOk = r.ok();
    auto line = [](bool ok, const QString &text) { return (ok ? QStringLiteral("[OK] ") : QStringLiteral("[FAILED] ")) + text; };
    QStringList lines;
    lines << line(r.filesRead, tr("The key files were read back."));
    lines << line(r.readmeOk, tr("README.txt is in the folder."));
    lines << line(r.myKeyWorks, tr("A test file opens with your key and your passphrase."));
    lines << line(r.recoveryWorks, tr("A test file opens with the recovery key and the recovery passphrase."));
    if (!r.error.isEmpty() && !r.ok())
        lines << r.error;
    findChild<QLabel *>(QStringLiteral("wizCheckResult"))->setText(lines.join(QLatin1Char('\n')));
    if (auto *page = qobject_cast<QWizardPage *>(findChild<QLineEdit *>(QStringLiteral("wizWord1"))->parentWidget()))
        emit page->completeChanged();
}

bool KeyWizard::commitToDevice()
{
    // 0.103.0 (item 212): the first time, where this device keeps the passphrase (asked before the keys are put on it)
    auto *remember = findChild<QCheckBox *>(QStringLiteral("wizRemember"));
    if (remember && remember->isChecked() && !secretplace::ask(this))
        return false; // (canceled: the writer is still at this step)
    qc::KeyRing &dev = qc::KeyRing::device();
    qc::Error e = qc::Error::None;
    const QByteArray mySecret = m_ring.exportSecretKey(m_keys.mine, &e);
    const QByteArray myPublic = m_ring.exportPublicKey(m_keys.mine, &e);
    const QByteArray recPublic = m_ring.exportPublicKey(m_keys.recovery, &e);
    if (mySecret.isEmpty() || myPublic.isEmpty() || recPublic.isEmpty() || dev.importKeys(mySecret).withSecret.isEmpty()
        || dev.importKeys(recPublic).imported.isEmpty()) {
        encui::notifyBox(this, tr("Create Keys"), tr("The keys could not be put on this device."), true);
        return false;
    }
    dev.importKeys(myPublic);
    QString err;
    // 0.99.0 (encryption review L4): keys that could not be written to this device's key ring would be gone at the next start
    if (!dev.save(qc::KeyRing::deviceDir(), &err)) {
        encui::notifyBox(this, tr("Create Keys"),
                         tr("The keys could not be saved on this device (%1). Nothing was changed; check the free space and the "
                            "rights of the program's data folder, and try again.")
                             .arg(err),
                         true);
        return false;
    }
    kf::setRoles(m_keys);
    dev.unlock(m_keys.mine, m_myPass);
    if (remember && remember->isChecked()) {
        const QString why = encui::rememberPassphrase(m_keys.mine, m_myPass);
        if (!why.isEmpty())
            encui::notifyBox(this, tr("Create Keys"), why, false);
    }
    m_committed = true;
    return true;
}

QWizardPage *KeyWizard::makeCopyPage()
{
    auto *p = new encui::FnPage;
    p->setTitle(tr("A second copy"));
    p->setSubTitle(tr("Your keys are on this device and in the folder. Keep a second copy of the folder at another place, for "
                      "example on a second USB stick. You can skip this."));
    auto *v = new QVBoxLayout(p);
    auto *row = new QHBoxLayout;
    auto *edit = new QLineEdit(p);
    edit->setObjectName(QStringLiteral("wizCopyFolder"));
    auto *choose = new QPushButton(tr("Choose..."), p);
    choose->setObjectName(QStringLiteral("wizCopyChoose"));
    auto *make = new QPushButton(tr("Copy the folder here"), p);
    make->setObjectName(QStringLiteral("wizCopyMake"));
    row->addWidget(edit, 1);
    row->addWidget(choose);
    row->addWidget(make);
    v->addLayout(row);
    v->addWidget(encui::wrapLabel(QString(), p, QStringLiteral("wizCopyResult")));
    v->addStretch(1);
    connect(choose, &QPushButton::clicked, this, [this, edit] {
        const QString d = encui::pickFolderDialog(this, tr("Place for the second copy"));
        if (!d.isEmpty())
            edit->setText(d);
    });
    connect(make, &QPushButton::clicked, this, [this] { makeSecondCopy(); });
    return p;
}

void KeyWizard::makeSecondCopy()
{
    auto *edit = findChild<QLineEdit *>(QStringLiteral("wizCopyFolder"));
    auto *res = findChild<QLabel *>(QStringLiteral("wizCopyResult"));
    const QString parent = edit->text().trimmed();
    QString why = kf::refusedPlace(parent, encui::projectFolders(), encui::backupFolder());
    if (why.isEmpty() && QDir::cleanPath(QFileInfo(parent).absoluteFilePath()) == QDir::cleanPath(QFileInfo(m_folder).absolutePath()))
        why = tr("This is the place of the first copy. Choose another place.");
    if (why.isEmpty() && !m_copy.isEmpty())
        why = QString();
    if (!why.isEmpty()) {
        res->setText(why);
        return;
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto w = kf::copyFolder(m_folder, parent);
    qb::crypto::keyfolder::CheckReport r;
    if (w.ok)
        r = kf::checkFolder(w.folder, m_myPass, m_recPass);
    QApplication::restoreOverrideCursor();
    if (!w.ok) {
        res->setText(w.error);
        return;
    }
    m_copy = w.folder;
    res->setText(r.ok() ? tr("The second copy is made and was checked: %1").arg(QDir::toNativeSeparators(w.folder))
                        : tr("The second copy was made, but the check failed. Make another one."));
}

// ===================================================================================================== the page

EncryptionPage::EncryptionPage(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("encryptionPage"));
    auto *v = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("Encryption locks the files of a project and its backups. Every project has a key of its own; your devices keep it by themselves. The six "
                                "words on its recovery sheet open the project when no device is left. The files are in the OpenPGP format, which GnuPG and Kleopatra "
                                "open without Quillbinder (see the manual)."),
                             this);
    intro->setWordWrap(true);
    hintlabel::style(intro);
    v->addWidget(intro);
    // 0.99.0 (Live Sync): where this device keeps its keys (the system's key store or the Quillbinder wallet)
    livesync::installWalletDialogs();
    const auto button = [this](QHBoxLayout *row, QPushButton *&b, const QString &text, const char *name, auto slot) {
        b = new QPushButton(text, this);
        b->setObjectName(QLatin1String(name));
        b->setAutoDefault(false);
        row->addWidget(b);
        connect(b, &QPushButton::clicked, this, slot);
    };

    auto *sw = new QGroupBox(tr("The open project"), this);
    auto *sv = new QVBoxLayout(sw);
    m_project = new QCheckBox(tr("Encrypted project"), sw);
    m_project->setObjectName(QStringLiteral("encProject"));
    m_backups = new QCheckBox(tr("Encrypted backups"), sw);
    m_backups->setObjectName(QStringLiteral("encBackups"));
    m_reason = new QLabel(sw);
    m_reason->setObjectName(QStringLiteral("encReason"));
    m_reason->setWordWrap(true);
    hintlabel::style(m_reason);
    // 0.100.0 (AU-10): the backups of an encrypted project are always encrypted: ticking "Encrypted project" shows
    // "Encrypted backups" as on (and fixed) at once, not only after OK; unticking brings its own state back
    connect(m_project, &QCheckBox::toggled, this, [this](bool on) { followProject(on); });
    sv->addWidget(m_project);
    sv->addWidget(m_backups);
    sv->addWidget(m_reason);
    // 0.113.0: a project from before gets a key of its own, when the writer wants it
    m_fromBefore = new QWidget(sw);
    auto *fromBefore = new QHBoxLayout(m_fromBefore);
    fromBefore->setContentsMargins(0, 0, 0, 0);
    auto *still = new QLabel(tr("It still uses your one key for everything. Change it over, and it gets a key and a sheet of its own."), m_fromBefore);
    still->setWordWrap(true);
    fromBefore->addWidget(still, 1);
    button(fromBefore, m_changeOver, tr("Change Over..."), "encChangeOver", [this] {
        if (qc::projectSwitches().changeOver) {
            qc::projectSwitches().changeOver();
            emit leaveWanted();
        }
    });
    sv->addWidget(m_fromBefore);
    v->addWidget(sw);

    // 0.113.0: every encrypted project of this device, with its recovery sheet
    auto *own = new QGroupBox(tr("Encrypted projects on this device"), this);
    auto *ov = new QVBoxLayout(own);
    m_projects = new QTreeWidget(own);
    m_projects->setObjectName(QStringLiteral("encProjectList"));
    m_projects->setRootIsDecorated(false);
    m_projects->setHeaderLabels({tr("Project"), tr("Recovery sheet"), tr("Made"), tr("Words tested")});
    m_projects->header()->setStretchLastSection(false);
    m_projects->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_projects->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_projects->setMinimumHeight(120);
    ov->addWidget(m_projects);
    m_noProjects = new QLabel(tr("None yet. Tick \"Encrypted project\" above."), own);
    m_noProjects->setObjectName(QStringLiteral("encNoProjects"));
    m_noProjects->setWordWrap(true);
    ov->addWidget(m_noProjects);
    // (Android 0.115.0) two rows of buttons here and for the old key below: a tablet held upright is narrower than all of them side by side in German
    auto *ownRow = new QHBoxLayout, *ownRow2 = new QHBoxLayout;
    button(ownRow, m_test, tr("Test the Words..."), "encTest", [this] { testWords(); });
    button(ownRow, m_newWords, tr("New Recovery Words..."), "encNewWords", [this] {
        if (qc::projectSwitches().newWords) {
            qc::projectSwitches().newWords();
            emit leaveWanted();
        }
    });
    button(ownRow, m_devices, tr("Devices..."), "encDevices", [this] {
        if (qc::projectSwitches().showAccess) {
            qc::projectSwitches().showAccess();
            emit leaveWanted();
        }
    });
    button(ownRow2, m_deleteOld, tr("Delete the Old Version..."), "encDeleteOld", [this] { deleteOldVersion(); });
    // 0.115.0: projects that are done with pile up in the list
    button(ownRow2, m_offList, tr("Remove From the List..."), "encOffList", [this] { removeFromList(); });
    ownRow->addStretch(1);
    ownRow2->addStretch(1);
    ov->addLayout(ownRow);
    ov->addLayout(ownRow2);
    connect(m_projects, &QTreeWidget::itemSelectionChanged, this, [this] { followSelection(); });
    v->addWidget(own);

    if (qc::Wallet::available()) { // 0.103.0 (item 212): the system's key store or a PIN
        auto *place = new secretplace::Box(this);
        v->addWidget(place);
    }

    auto *keys = new QGroupBox(tr("Your key from before version 0.113"), this);
    auto *kv = new QVBoxLayout(keys);
    m_list = new QTreeWidget(keys);
    m_list->setObjectName(QStringLiteral("encKeyList"));
    m_list->setRootIsDecorated(false);
    m_list->setColumnCount(3);
    m_list->setHeaderLabels({tr("Key"), tr("Fingerprint"), tr("Here")});
    m_list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_list->setMinimumHeight(90);
    kv->addWidget(m_list);
    m_empty = new QLabel(keys);
    m_empty->setObjectName(QStringLiteral("encNoKeys"));
    m_empty->setWordWrap(true);
    kv->addWidget(m_empty);
    auto *row = new QHBoxLayout, *row2 = new QHBoxLayout;
    button(row, m_import, tr("Import Keys..."), "encImport", [this] { importKeys(); });
    button(row, m_importFile, tr("Import a Key File..."), "encImportFile", [this] { importKeyFile(); });
    button(row2, m_export, tr("Export Keys..."), "encExport", [this] { exportKeys(); });
    button(row2, m_forget, tr("Forget the passphrase on this device"), "encForget", [this] { forgetPassphrase(); });
    row->addStretch(1);
    row2->addStretch(1);
    kv->addLayout(row);
    kv->addLayout(row2);
    v->addWidget(keys);
    v->addStretch(1);
    refresh();
}

void EncryptionPage::say(const QString &title, const QString &text, bool warning) { encui::notifyBox(this, title, text, warning); }

bool EncryptionPage::refusedHere(const QString &folder)
{
    const QString why = kf::refusedPlace(folder, encui::projectFolders(), encui::backupFolder());
    if (why.isEmpty())
        return false;
    say(tr("This place is not allowed"), why, true);
    return true;
}

void EncryptionPage::refresh()
{
    qc::KeyRing &ring = qc::KeyRing::device();
    const kf::Roles roles = kf::roles();
    m_list->clear();
    for (const qc::KeyInfo &k : ring.keys()) {
        // (0.113.0: the projects have their own list above; the keys that the program makes for them are not the writer's to look after)
        if (k.userId.startsWith(QLatin1String("Quillbinder project #")) || k.userId.startsWith(QLatin1String("Quillbinder recovery key #"))
            || k.userId == QLatin1String("Quillbinder device key"))
            continue;
        QString role = tr("Other key");
        if (k.fingerprint == roles.mine)
            role = tr("My key");
        else if (k.fingerprint == roles.recovery)
            role = tr("Recovery key");
        else if (!k.secret && k.userId == QLatin1String("Quillbinder Server")) // (0.112.0: nas-server/src/Locks.cpp makes it)
            role = tr("Key of a server");
        QString here = k.secret ? (k.unlocked ? tr("secret part, unlocked") : tr("secret part, locked")) : tr("public part only");
        auto *it = new QTreeWidgetItem(m_list, {role, qc::groupedFingerprint(k.fingerprint), here});
        it->setData(0, Qt::UserRole, k.fingerprint);
    }
    m_empty->setVisible(m_list->topLevelItemCount() == 0);
    m_list->setVisible(m_list->topLevelItemCount() != 0);
    const QString noKeys = tr("None on this device. Projects and backups that were encrypted before version 0.113 need it: Import Keys takes it from the key folder on "
                              "your USB stick.");
    m_empty->setText(aboutdialog::oneLine(noKeys));   // (0.100.0, item 143: one short line; the whole text is the tool tip)
    m_empty->setToolTip(noKeys);
    const bool haveMine = !roles.mine.isEmpty() && ring.hasSecret(roles.mine);
    m_export->setEnabled(haveMine);
    m_forget->setEnabled(haveMine);

    const qc::ProjectSwitches &ps = qc::projectSwitches();
    const bool open = ps.projectOpen && ps.projectOpen();
    const bool ready = open && qc::available();
    const bool scriv = open && ps.isScrivenerProject && ps.isScrivenerProject();
    QStringList reasons;
    m_backups->blockSignals(true);
    m_project->blockSignals(true);
    const bool projectOn = open && ps.projectEncrypted && ps.projectEncrypted();
    m_backupsOwn = open && ps.backupsEncrypted && ps.backupsEncrypted();
    m_backups->setChecked(m_backupsOwn || projectOn);
    m_project->setChecked(projectOn);
    m_backups->blockSignals(false);
    m_project->blockSignals(false);
    if (!open)
        reasons << tr("No project is open: the two switches belong to the open project.");
    else if (!qc::available())
        reasons << qc::errorText(qc::Error::Unavailable);
    if (scriv)
        reasons << tr("A project in Scrivener's format cannot be encrypted: Scrivener could not open its files. Its backups can be "
                      "encrypted; that switch belongs to each computer, so switch it on on every computer that makes backups of "
                      "the project.");
    m_backups->setEnabled(ready && !m_project->isChecked());
    m_backups->setToolTip(m_project->isChecked() ? tr("The backups of an encrypted project are always encrypted.") : QString());
    m_project->setEnabled(ready && !scriv);
    m_reason->setText(reasons.join(QLatin1Char(' ')));
    m_reason->setVisible(!reasons.isEmpty());
    m_fromBefore->setVisible(ready && ps.fromBefore && ps.fromBefore() && ps.changeOver);
    refreshProjects();
}

// 0.113.0: every project that this device has or had access to, and the open one when it still uses the key of before
void EncryptionPage::refreshProjects()
{
    const QTreeWidgetItem *had = m_projects->selectedItems().value(0);
    QString select = had ? had->data(0, Qt::UserRole).toString() : QString();
    const qc::ProjectSwitches &ps = qc::projectSwitches();
    const QString openFolder = ps.projectOpen && ps.projectOpen() && ps.projectFolders ? ps.projectFolders().value(0) : QString();
    const qc::ProjectSettings open = openFolder.isEmpty() ? qc::ProjectSettings() : qc::settingsOf(openFolder);
    if (select.isEmpty())
        select = open.keySet;
    m_projects->clear();
    const auto day = [](const QString &utc) {
        const QDateTime t = QDateTime::fromString(utc, Qt::ISODate).toLocalTime();
        return t.isValid() ? t.toString(QStringLiteral("yyyy-MM-dd")) : QString();
    };
    const auto add = [&](const QStringList &columns, const QString &set, bool isOpen, bool red, const QString &tip) {
        auto *it = new QTreeWidgetItem(m_projects, columns);
        it->setData(0, Qt::UserRole, set);
        it->setData(0, Qt::UserRole + 1, isOpen);
        for (int c = 0; c < columns.size(); ++c) {
            it->setToolTip(c, tip);
            if (red && c > 0)
                it->setForeground(c, QColor(0xc0, 0x39, 0x2b));
            if (isOpen) {
                QFont f = it->font(c);
                f.setBold(true);
                it->setFont(c, f);
            }
        }
        if (!set.isEmpty() && set == select)
            it->setSelected(true);
    };
    if ((open.encryptedProject || open.encryptedBackups) && open.keySet.isEmpty())
        add({tr("The open project"), tr("no sheet of its own"), QString(), QString()}, QString(), true, true,
            tr("This project was encrypted before version 0.113, with your one key for everything. It opens as before."));
    QList<pk::Kept> all = pk::kept();
    all.removeIf([&](const pk::Kept &k) { return k.offList && k.set != open.keySet; });
    std::sort(all.begin(), all.end(), [&](const pk::Kept &a, const pk::Kept &b) {
        if ((a.set == open.keySet) != (b.set == open.keySet))
            return a.set == open.keySet;
        return a.title.localeAwareCompare(b.title) < 0;
    });
    for (const pk::Kept &k : std::as_const(all)) {
        const bool owner = k.right == pk::Right::Own;
        const QString name = QStringLiteral("%1 (#%2)").arg(k.title.isEmpty() ? tr("Project") : k.title, k.id);
        add({name, owner ? k.sheet : tr("at the project's owner"), owner ? day(k.sheetMade) : QString(),
             !owner ? QString() : k.tested.isEmpty() ? tr("never") : day(k.tested)},
            k.set, k.set == open.keySet, false,
            k.sheetDevice.isEmpty() || !owner ? QDir::toNativeSeparators(k.folder) : tr("%1\nThe sheet was made on %2.").arg(QDir::toNativeSeparators(k.folder), k.sheetDevice));
    }
    const bool any = m_projects->topLevelItemCount() > 0;
    m_projects->setVisible(any);
    m_noProjects->setVisible(!any);
    followSelection();
}

void EncryptionPage::followSelection()
{
    const QTreeWidgetItem *it = m_projects->selectedItems().value(0);
    const QString set = it ? it->data(0, Qt::UserRole).toString() : QString();
    const bool isOpen = it && it->data(0, Qt::UserRole + 1).toBool();
    const bool owner = !set.isEmpty() && pk::keptOf(set).right == pk::Right::Own;
    const QString openFirst = !set.isEmpty() && !isOpen ? tr("Open the project first.") : QString();
    m_test->setEnabled(owner);
    m_newWords->setEnabled(owner && isOpen && qc::projectSwitches().newWords);
    m_newWords->setToolTip(openFirst);
    m_devices->setEnabled(!set.isEmpty() && isOpen && qc::projectSwitches().showAccess);
    m_devices->setToolTip(openFirst);
    m_offList->setEnabled(!set.isEmpty() && !isOpen);
    m_offList->setToolTip(isOpen ? tr("This project is open. Close it first.") : QString());
    // the folder of before a project was changed over, for as long as it is there
    const QString old = set.isEmpty() ? QString() : pk::keptOf(set).oldFolder;
    m_deleteOld->setVisible(!old.isEmpty() && QFileInfo(old).isDir());
    m_deleteOld->setToolTip(QDir::toNativeSeparators(old));
}

// Only the entry goes. (Without what this device keeps of a project, its backups would ask for the six words here: that stays.)
void EncryptionPage::removeFromList()
{
    QTreeWidgetItem *it = m_projects->selectedItems().value(0);
    const pk::Kept k = it ? pk::keptOf(it->data(0, Qt::UserRole).toString()) : pk::Kept();
    if (k.set.isEmpty() || it->data(0, Qt::UserRole + 1).toBool())
        return;
    const QString name = QStringLiteral("%1 (#%2)").arg(k.title.isEmpty() ? tr("Project") : k.title, k.id);
    QString text = tr("Remove “%1” from this list?\n\nOnly the entry goes. The project, its backups, and the key on this device stay, and this device opens them by itself as before. "
                      "The project comes back into the list when you open it.")
                       .arg(name);
    text += QStringLiteral("\n\n")
            + (k.right == pk::Right::Own ? tr("Keep recovery sheet %1 for as long as you keep a copy or a backup of the project: on another device only its six words open them.").arg(k.sheet)
                                         : tr("The recovery sheet of this project is with its owner."));
    if (!k.oldFolder.isEmpty() && QFileInfo(k.oldFolder).isDir())
        text += QStringLiteral("\n\n") + tr("The old version of the project, which is not encrypted with its new key, is still there: %1").arg(QDir::toNativeSeparators(k.oldFolder));
    if (!encui::confirmBox(this, tr("Remove From the List"), text))
        return;
    const int row = m_projects->indexOfTopLevelItem(it);
    pk::setOffList(k.set, true);
    refreshProjects();
    // the next one, so that several can go one after the other
    if (const int n = m_projects->topLevelItemCount(); n > 0) {
        m_projects->clearSelection();
        QTreeWidgetItem *next = m_projects->topLevelItem(qMin(row, n - 1));
        next->setSelected(true);
        m_projects->setCurrentItem(next);
        followSelection();
    }
}

void EncryptionPage::deleteOldVersion()
{
    const QTreeWidgetItem *it = m_projects->selectedItems().value(0);
    const pk::Kept k = it ? pk::keptOf(it->data(0, Qt::UserRole).toString()) : pk::Kept();
    const QString title = tr("Delete the Old Version");
    if (k.set.isEmpty() || k.oldFolder.isEmpty())
        return;
    // the new version has to be there, whole, and open with its new key
    QString why;
    const qc::ProjectSettings now = qc::settingsOf(k.folder);
    if (now.keySet != k.set || !now.converting.isEmpty() || QDir(k.folder).entryList({QStringLiteral("*.qbx")}, QDir::Files).isEmpty() || pk::open(k.folder, &why) != qc::Access::Ready) {
        say(title, tr("The old version was not deleted, because the project itself does not open here just now: %1").arg(why.isEmpty() ? QDir::toNativeSeparators(k.folder) : why), true);
        return;
    }
    if (!encui::confirmBox(this, title,
                     tr("Delete the old version of “%1” for good?\n\n%2\n\nDo this when you have opened the project and everything is there. The project itself and its backups stay.")
                         .arg(k.title, QDir::toNativeSeparators(k.oldFolder))))
        return;
    if (!qb::oldversion::remove(k.oldFolder, &why)) {
        say(title, why, true);
        return;
    }
    pk::setOldVersion(k.set, QString());
    refreshProjects();
}

// Test the Words...: whether the words of a sheet are the right ones. Nothing is changed.
void EncryptionPage::testWords()
{
    const QTreeWidgetItem *it = m_projects->selectedItems().value(0);
    const pk::Kept k = it ? pk::keptOf(it->data(0, Qt::UserRole).toString()) : pk::Kept();
    if (k.set.isEmpty())
        return;
    const bool right = sheetui::askWords(this, tr("Test the Words"), tr("Type the words of the recovery sheet of \u201c%1\u201d. Quillbinder says whether they are right. Nothing is changed.").arg(k.title), k.sheet,
                                         tr("Test"), [&](const QString &words) {
                                             return pk::wordsOpen(k.projectFile, words) ? QString()
                                                                                         : tr("These are not the words of sheet %1. Compare the number on your sheet, and each word.").arg(k.sheet);
                                         });
    if (!right)
        return;
    pk::setTested(k.set);
    refreshProjects();
    say(tr("Test the Words"), tr("The words are right: sheet %1 opens \u201c%2\u201d and its backups.").arg(k.sheet, k.title));
}

// the switch "Encrypted project" was ticked or unticked (by hand or by refresh)
void EncryptionPage::followProject(bool on)
{
    if (m_following)
        return;
    m_following = true;
    const qc::ProjectSwitches &ps = qc::projectSwitches();
    const bool open = ps.projectOpen && ps.projectOpen();
    const bool ready = open && qc::available();
    if (on) {
        if (m_backups->isEnabled())
            m_backupsOwn = m_backups->isChecked();
        m_backups->setChecked(true);
        m_backups->setEnabled(false);
        m_backups->setToolTip(tr("The backups of an encrypted project are always encrypted."));
    } else {
        m_backups->setChecked(m_backupsOwn);
        m_backups->setEnabled(ready);
        m_backups->setToolTip(QString());
    }
    m_following = false;
}

bool EncryptionPage::apply(QStringList *errors)
{
    const qc::ProjectSwitches &ps = qc::projectSwitches();
    bool ok = true;
    auto one = [&](QCheckBox *box, const std::function<bool()> &get, const std::function<bool(bool, QString *)> &set) {
        if (!box->isEnabled() || !get || !set || get() == box->isChecked())
            return;
        QString err;
        if (!set(box->isChecked(), &err)) {
            ok = false;
            if (errors)
                *errors << (err.isEmpty() ? tr("The switch \"%1\" could not be changed.").arg(box->text()) : err);
        }
    };
    // (0.113.0: the project first: it gets one sheet for both)
    one(m_project, ps.projectEncrypted, ps.setProjectEncrypted);
    one(m_backups, ps.backupsEncrypted, ps.setBackupsEncrypted);
    refresh();
    return ok;
}

void EncryptionPage::importKeys()
{
    const QString folder = encui::pickFolderDialog(this, tr("Choose the key folder"));
    if (folder.isEmpty())
        return;
    const auto a = encui::askPassphraseBox(this, tr("Import Keys"), tr("Type the passphrase of your key."));
    if (!a.ok)
        return;
    qc::KeyRing &ring = qc::KeyRing::device();
    const QByteArray pass = a.passphrase.toUtf8();
    const bool remember = a.remember && secretplace::ask(this);
    const auto r = kf::importFolder(ring, folder, pass);
    if (!r.ok) {
        say(tr("Import Keys"), r.error, true);
        return;
    }
    kf::Roles roles = kf::roles();
    roles.mine = r.mine;
    if (!r.recovery.isEmpty())
        roles.recovery = r.recovery;
    kf::setRoles(roles);
    QString err;
    const bool savedRing = ring.save(qc::KeyRing::deviceDir(), &err);
    QString text = tr("Your key is on this device now.");
    if (!savedRing)
        text = tr("Your key is on this device for this session only: it could not be saved (%1), so it will be gone at the next "
                  "start. Check the free space and the rights of the program's data folder, then import it again.")
                   .arg(err);
    if (remember) {
        const QString why = encui::rememberPassphrase(r.mine, pass);
        if (!why.isEmpty())
            text += QLatin1Char(' ') + why;
    }
    if (!r.notes.isEmpty())
        text += QLatin1Char('\n') + r.notes.join(QLatin1Char('\n'));
    say(tr("Import Keys"), text);
    refresh();
}

void EncryptionPage::importKeyFile()
{
    const QString file = [&] {
        if (hooks().pickFile)
            return hooks().pickFile(this, tr("Choose a key file"));
        return QFileDialog::getOpenFileName(this, tr("Choose a key file"), QString(),
                                            tr("Key files (*.asc *.gpg *.pgp);;All files (*)"));
    }();
    if (file.isEmpty())
        return;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) {
        say(tr("Import a Key File"), tr("The file could not be read."), true);
        return;
    }
    const QByteArray data = f.readAll();
    // a secret key needs its passphrase; ask only then (a public key is read without)
    qc::KeyRing probe;
    const qc::ImportReport pr = probe.importKeys(data);
    QByteArray pass;
    bool remember = false;
    if (!pr.withSecret.isEmpty()) {
        const auto a = encui::askPassphraseBox(this, tr("Import a Key File"), tr("Type the passphrase of this key."));
        if (!a.ok)
            return;
        pass = a.passphrase.toUtf8();
        remember = a.remember && secretplace::ask(this);
    }
    qc::KeyRing &ring = qc::KeyRing::device();
    const auto r = kf::importKeyFile(ring, data, pass);
    if (!r.ok) {
        say(tr("Import a Key File"), r.error, true);
        return;
    }
    kf::Roles roles = kf::roles();
    QString text;
    if (!r.mine.isEmpty()) {
        roles.mine = r.mine;
        text = tr("The key is on this device as your key.");
        if (remember) {
            const QString why = encui::rememberPassphrase(r.mine, pass);
            if (!why.isEmpty())
                text += QLatin1Char(' ') + why;
        }
        if (roles.recovery.isEmpty())
            text += QLatin1Char(' ') + tr("There is no recovery key yet: import its public file (recovery-key-public.asc) with Import "
                                          "a Key File.");
    } else if (!roles.mine.isEmpty() && roles.recovery.isEmpty()) {
        roles.recovery = r.recovery;
        text = tr("The key is on this device as the recovery key.");
    } else {
        text = tr("The public key is on this device. It is not your key and not the recovery key.");
    }
    kf::setRoles(roles);
    QString err;
    if (!ring.save(qc::KeyRing::deviceDir(), &err))
        text = tr("The key is on this device for this session only: it could not be saved (%1), so it will be gone at the next "
                  "start. Check the free space and the rights of the program's data folder, then import it again.")
                   .arg(err);
    if (!r.notes.isEmpty())
        text += QLatin1Char('\n') + r.notes.join(QLatin1Char('\n'));
    say(tr("Import a Key File"), text);
    refresh();
}

void EncryptionPage::exportKeys()
{
    const QString parent = encui::pickFolderDialog(this, tr("Where to write the keys"));
    if (parent.isEmpty() || refusedHere(parent))
        return;
    const QDate today = hooks().today ? hooks().today() : QDate::currentDate();
    const auto w = kf::exportKeys(qc::KeyRing::device(), kf::roles(), parent, today);
    if (!w.ok) {
        say(tr("Export Keys"), w.error, true);
        return;
    }
    say(tr("Export Keys"), tr("The keys are in the folder %1. It holds your key (locked by your passphrase), the public parts and a "
                              "README.txt. The recovery key's secret part is only in the key folder that you made with them.")
                               .arg(QDir::toNativeSeparators(w.folder)));
}

void EncryptionPage::forgetPassphrase()
{
    const kf::Roles roles = kf::roles();
    if (roles.mine.isEmpty())
        return;
    if (!encui::confirmBox(this, tr("Forget the passphrase"),
                           tr("Quillbinder forgets the passphrase on this device and locks your key. It will ask for the passphrase "
                              "again when it needs it. An encrypted project that is open stays unlocked until it is closed. "
                              "Continue?")))
        return;
    // REST-5: the key store answers in the background; the page stays usable and goes on when it has answered
    const QString fingerprint = roles.mine;
    setEnabled(false);
    QPointer<EncryptionPage> self(this);
    qc::KeyStore::system().removeAsync(qc::KeyStore::passphraseEntry(fingerprint), QCoreApplication::instance(),
                                       [self, fingerprint](qc::KeyStore::Status st, const QByteArray &, const QString &err) {
        vault::lockWhenIdle(fingerprint); // (an open encrypted project keeps its key until it closes)
        if (!self)
            return;
        self->setEnabled(true);
        if (st == qc::KeyStore::Status::Ok || st == qc::KeyStore::Status::NotFound)
            self->say(tr("Forget the passphrase"), tr("The passphrase is forgotten on this device."));
        else
            self->say(tr("Forget the passphrase"), tr("The system's key store would not remove the passphrase: %1").arg(err), true);
        self->refresh();
    });
}

} // namespace qb
