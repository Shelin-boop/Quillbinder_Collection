// The window's part of the encrypted project (0.99.0, item 113, part 2): see ProjectCryptoUi.h.
#include "ui/ProjectCryptoUi.h"
#include "core/TestSwitches.h"

#include "core/Project.h"
#include "core/SaveBatch.h"
#include "core/SyncSafety.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectSwitches.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"

#include <QApplication>
#include <QFile>
#include <QDir>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFileInfo>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QProgressDialog>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QTimer>
#include <QVBoxLayout>

#include <memory>

namespace qb {
namespace ui {

namespace {
QString say(const char *text) { return QCoreApplication::translate("qb::ui::ProjectCrypto", text); }

// the message for keys that are not on this device; true when keys were imported (try again)
bool missingKeys(QWidget *parent, const QString &what, const QString &text, const QStringList &needed)
{
    QMessageBox box(QMessageBox::Warning, what, text, QMessageBox::NoButton, parent);
    box.setObjectName(QStringLiteral("encryptionKeyMissing"));
    QPushButton *import = nullptr;
    if (crypto::importKeysHandler()) {
        import = box.addButton(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Import Keys...")), QMessageBox::AcceptRole);
        import->setObjectName(QStringLiteral("encryptionImportKeys"));
    }
    box.addButton(QMessageBox::Cancel);
    box.exec();
    if (import && box.clickedButton() == import)
        return crypto::importKeysHandler()(parent, needed);
    return false;
}

// the secret keys of this device's ring whose encryption subkey is one of these key ids
QStringList keysFor(const QStringList &keyIds, bool *anyUnlocked)
{
    *anyUnlocked = false;
    QStringList out;
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    for (const crypto::KeyInfo &k : crypto::KeyRing::device().keys()) {
        if (!k.secret || !keyIds.contains(k.encryptionFingerprint.right(16).toUpper()))
            continue;
        if (k.unlocked)
            *anyUnlocked = true;
        out << k.fingerprint;
    }
    return out;
}
} // namespace

bool unlockKey(QWidget *parent, const QString &fingerprint, const QString &what, const QString &why)
{
    crypto::KeyInfo info;
    {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        info = crypto::KeyRing::device().key(fingerprint);
        if (info.unlocked)
            return true;
    }
    QDialog dlg(parent);
    dlg.setObjectName(QStringLiteral("unlockDialog"));
    dlg.setWindowTitle(what);
    auto *lay = new QVBoxLayout(&dlg);
    auto *intro = new QLabel(why + QStringLiteral("\n\n")
                                 + say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Key: %1\n%2")).arg(info.userId, crypto::groupedFingerprint(fingerprint)),
                             &dlg);
    intro->setWordWrap(true);
    intro->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(intro);
    auto *pass = new QLineEdit(&dlg);
    pass->setObjectName(QStringLiteral("unlockPassphrase"));
    pass->setEchoMode(QLineEdit::Password);
    pass->setPlaceholderText(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Passphrase")));
    lay->addWidget(pass);
    auto *wrong = new QLabel(&dlg);
    wrong->setObjectName(QStringLiteral("unlockWrong"));
    wrong->setStyleSheet(QStringLiteral("color: #c0392b;"));
    wrong->hide();
    lay->addWidget(wrong);
    auto *kept = new QLabel(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Quillbinder keeps the passphrase in the key store of this device (%1), so that it is asked "
                                "for only once."))
                                .arg(crypto::KeyStore::system().name()),
                            &dlg);
    kept->setWordWrap(true);
    lay->addWidget(kept);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    buttons->button(QDialogButtonBox::Ok)->setText(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Unlock")));
    lay->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    bool done = false;
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, [&] {
        QByteArray p = pass->text().toUtf8();
        // REST-5: the key is unlocked here; keeping the passphrase goes on in the background (the dialog does not wait for the store)
        const crypto::Error e = crypto::unlockAndRememberAsync(fingerprint, p, QCoreApplication::instance());
        crypto::wipe(p);
        pass->clear();
        if (e == crypto::Error::None) {
            done = true;
            dlg.accept();
            return;
        }
        wrong->setText(crypto::errorText(e));
        wrong->show();
        pass->setFocus();
    });
    dlg.resize(520, dlg.sizeHint().height());
    dlg.exec();
    return done;
}

bool unlockForFolder(QWidget *parent, const QString &projectFolder, const QString &what)
{
    for (int round = 0; round < 3; ++round) {
        QString fp;
        const crypto::Access a = crypto::accessFor(projectFolder, &fp);
        switch (a) {
        case crypto::Access::Plain:
        case crypto::Access::Ready:
            return true;
        case crypto::Access::NeedsPassphrase:
            return unlockKey(parent, fp, what, crypto::accessText(a, projectFolder));
        case crypto::Access::Unavailable: {
            QMessageBox box(QMessageBox::Warning, what, crypto::accessText(a, projectFolder), QMessageBox::Ok, parent);
            box.setObjectName(QStringLiteral("encryptionUnavailable"));
            box.exec();
            return false;
        }
        case crypto::Access::NoSecretKey:
            if (!missingKeys(parent, what, crypto::accessText(a, projectFolder), crypto::settingsOf(projectFolder).recipients.list()))
                return false;
            break; // keys came in: look again
        case crypto::Access::PublicKeyMissing: // 0.99.0 (encryption review H3): the same box; Import Keys brings the public key
            if (!missingKeys(parent, what, crypto::accessText(a, projectFolder), crypto::settingsOf(projectFolder).recipients.list()))
                return false;
            break;
        case crypto::Access::MarkerDamaged: { // 0.99.0 (encryption review M3)
            QMessageBox box(QMessageBox::Warning, what, crypto::accessText(a, projectFolder), QMessageBox::Ok, parent);
            box.setObjectName(QStringLiteral("encryptionMarkerDamaged"));
            box.exec();
            return false;
        }
        }
    }
    return false;
}

bool unlockForFile(QWidget *parent, const QString &file, const QString &what)
{
    const QStringList ids = crypto::messageKeyIds(file);
    if (ids.isEmpty())
        return true; // not encrypted (or not readable: the restore says so)
    for (int round = 0; round < 3; ++round) {
        bool unlocked = false;
        const QStringList keys = keysFor(ids, &unlocked);
        if (unlocked)
            return true;
        if (!keys.isEmpty())
            return unlockKey(parent, keys.first(), what,
                             say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "%1 is encrypted. Enter the passphrase of your key to decrypt it.")).arg(QFileInfo(file).fileName()));
        if (!missingKeys(parent, what,
                         say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "%1 is encrypted to keys whose secret part is not on this device (key ids %2). Import your key "
                             "on this device to decrypt it. Nothing was changed."))
                             .arg(QFileInfo(file).fileName(), ids.join(QStringLiteral(", "))),
                         ids))
            return false;
    }
    return false;
}

bool finishConversion(QWidget *parent, const QString &projectFolder, QString *error)
{
    const crypto::ProjectSettings s = crypto::settingsOf(projectFolder);
    if (s.converting.isEmpty())
        return true;
    const QDateTime since = QDateTime::fromString(s.convertingSince, Qt::ISODate);
    const bool mine = s.convertingDevice == syncsafe::machineKey();
    if (!mine && since.isValid() && since.secsTo(QDateTime::currentDateTimeUtc()) < savebatch::kOtherSaveWait)
        return true; // another computer is at it (its files may still be arriving): it finishes it
    QProgressDialog dlg(s.converting == QLatin1String("encrypt") ? say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Encrypting the project's files..."))
                                                                  : say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Decrypting the project's files...")),
                        say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Stop")), 0, 100, parent);
    dlg.setObjectName(QStringLiteral("encryptionProgress"));
    dlg.setWindowModality(Qt::WindowModal);
    dlg.setMinimumDuration(300);
    const bool ok = crypto::finishConversion(
        projectFolder,
        [&dlg](int done, int total) {
            dlg.setMaximum(qMax(1, total));
            dlg.setValue(done);
            QApplication::processEvents();
            return !dlg.wasCanceled();
        },
        error);
    dlg.reset();
    return ok;
}

// 0.112.0: not while Live Sync shares the project, also with Live Sync turned off. The switch rewrites every file and closes the
// project for it, while the service goes on with the files it knows: text written on the hosting device afterwards was lost, and
// a joined device's copy could not be opened any more (tried 2026-12-28).
static bool canSwitchEncryption(const MainWindow *window, const Project *p, QString *reason)
{
    if (!crypto::canChangeProjectEncryption(p, reason))
        return false;
    bool hostedHere = false;
    if (!window->liveSyncShared(p->indexPath(), &hostedHere))
        return true;
    *reason = hostedHere ? say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "This project is shared with Live Sync. Choose Stop Sharing in the menu of the Live Sync button "
                               "first. Then change the encryption, and share the project again."))
                         : say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "This is a shared project that another device hosts. Its encryption is changed on that device, after "
                               "Stop Sharing there. To make this copy a project of its own, choose Leave in the menu of the Live Sync button."));
    return false;
}

bool changeProjectEncryption(MainWindow *window, bool on, const crypto::Recipients &recipients, QString *error)
{
    Project *p = window ? window->project() : nullptr;
    if (!p)
        return false;
    QString reason;
    if (!canSwitchEncryption(window, p, &reason)) {
        if (error)
            *error = reason;
        return false;
    }
    if (on == crypto::projectEncrypted(p) && crypto::settingsOf(p->folderPath()).converting.isEmpty())
        return true;
    const QString title = on ? say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Encrypt Project")) : say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Decrypt Project"));
    if (!on && !unlockForFolder(window, p->folderPath(), title)) {
        if (error)
            *error = crypto::errorText(crypto::Error::Locked);
        return false;
    }
    if (on && !recipients.isComplete()) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "The project needs the writer's key and the recovery key."));
        return false;
    }
    const QString folder = p->folderPath();
    const QString file = p->indexPath();
    const bool scrivenerFormat = !p->scrivenerPath.isEmpty();
    if (!p->save(error))
        return false;
    if (!window->closeProject()) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "The project could not be closed, so its files were not converted."));
        return false;
    }
    QProgressDialog dlg(on ? say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Encrypting the project's files...")) : say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Decrypting the project's files...")), say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Stop")), 0,
                        100, window);
    dlg.setObjectName(QStringLiteral("encryptionProgress"));
    dlg.setWindowModality(Qt::WindowModal);
    dlg.setMinimumDuration(300);
    auto progress = [&dlg](int done, int total) {
        dlg.setMaximum(qMax(1, total));
        dlg.setValue(done);
        QApplication::processEvents();
        return !dlg.wasCanceled();
    };
    const bool ok = on ? crypto::encryptFolder(folder, recipients, progress, error) : crypto::decryptFolder(folder, progress, error);
    dlg.reset();
    // 0.109.0 (the audit of 2026-12-18, item 397): the project file of an encrypted project does not carry its title in its name
    // ("project.qbx"; the program finds it by its folder); the folder keeps the name the writer gave it
    QString opened = file;
    if (ok && on && !scrivenerFormat) {
        const QString neutral = QDir(folder).filePath(QStringLiteral("project.qbx"));
        if (QFileInfo(file).fileName() != QLatin1String("project.qbx") && !QFileInfo::exists(neutral) && QFile::rename(file, neutral))
            opened = neutral;
    }
    // opened again in whatever state it is in (a conversion that failed is finished at the next opening)
    window->openProject(opened);
    return ok;
}

namespace {
// switch 2 asked for while File > Options is open: (folder, on), until the conversion runs
struct Pending {
    QString folder;
    bool on = false;
};
Pending &pending()
{
    static Pending p;
    return p;
}

crypto::Recipients deviceRecipients()
{
    const crypto::keyfolder::Roles r = crypto::keyfolder::roles();
    return crypto::Recipients{r.mine.toUpper(), r.recovery.toUpper()};
}

QSet<QString> secretKeysHere()
{
    QSet<QString> out;
    std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
    for (const crypto::KeyInfo &k : crypto::KeyRing::device().keys())
        if (k.secret)
            out.insert(k.fingerprint);
    return out;
}
} // namespace

namespace {
// 0.103.0 (item 211): the note while the system's key store is waited for, inside the program's own window. It is no window: the key
// store's window (KWallet's, GNOME's) asks for a password meanwhile, and a window of Quillbinder's would come in front of it and take
// the keyboard. While it is there nothing else of the program takes the mouse or the keyboard, as with a modal window.
class KeyStoreNote : public QWidget {
public:
    KeyStoreNote(QWidget *host, QEventLoop *loop) : QWidget(host), m_loop(loop)
    {
        setObjectName(QStringLiteral("keyStoreWait"));
        setAttribute(Qt::WA_StyledBackground, true);
        setGeometry(host->rect());
        auto *outer = new QVBoxLayout(this);
        auto *box = new QFrame(this);
        box->setObjectName(QStringLiteral("keyStoreWaitBox"));
        box->setFrameShape(QFrame::StyledPanel);
        box->setAutoFillBackground(true);
        box->setBackgroundRole(QPalette::Window);
        box->setMaximumWidth(460);
        auto *lay = new QVBoxLayout(box);
        auto *title = new QLabel(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Waiting for the key store")), box);
        QFont f = title->font();
        f.setBold(true);
        title->setFont(f);
        lay->addWidget(title);
        auto *text = new QLabel(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Quillbinder is waiting for the system's key store (%1). It may be asking for the password of your "
                                    "wallet or keyring in a window of its own."))
                                    .arg(crypto::KeyStore::at(crypto::KeyStore::Place::System).name()),
                                box);
        text->setWordWrap(true);
        lay->addWidget(text);
        auto *row = new QHBoxLayout;
        row->addStretch(1);
        auto *stop = new QPushButton(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Stop waiting")), box);
        stop->setObjectName(QStringLiteral("keyStoreWaitStop"));
        stop->setAutoDefault(false);
        row->addWidget(stop);
        lay->addLayout(row);
        outer->addStretch(1);
        auto *middle = new QHBoxLayout;
        middle->addStretch(1);
        middle->addWidget(box, 4);
        middle->addStretch(1);
        outer->addLayout(middle);
        outer->addStretch(1);
        connect(stop, &QPushButton::clicked, this, [this] {
            stopped = true;
            m_loop->quit();
        });
        m_focusBefore = host->focusWidget();
        show();
        raise();
        stop->setFocus(); // (the focus inside this window; the window itself is not brought to the front)
        qApp->installEventFilter(this);
    }
    ~KeyStoreNote() override
    {
        qApp->removeEventFilter(this);
        if (m_focusBefore)
            m_focusBefore->setFocus();
    }
    bool stopped = false;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        QColor c = palette().color(QPalette::Window);
        c.setAlpha(170);
        p.fillRect(rect(), c);
    }
    bool eventFilter(QObject *o, QEvent *e) override
    {
        auto *w = qobject_cast<QWidget *>(o);
        switch (e->type()) {
        case QEvent::Resize:
            if (w && w == parentWidget())
                setGeometry(parentWidget()->rect());
            return false;
        case QEvent::Close:
            if (w && w->isWindow()) { // (a window stays until the wait is over)
                e->ignore();
                return true;
            }
            return false;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::Wheel:
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::Shortcut:
        case QEvent::ShortcutOverride:
        case QEvent::ContextMenu:
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::DragEnter:
        case QEvent::Drop:
            // (a QWindow hands its events on to the widgets: they are looked at there)
            return w && w != this && !isAncestorOf(w);
        default:
            return false;
        }
    }

private:
    QEventLoop *m_loop;
    QPointer<QWidget> m_focusBefore;
};
} // namespace

// REST-5: the wait for the system's key store that the window thread makes (a key read when a project opens): after a moment this
// note comes with "Stop waiting"; the writer's wallet prompt may take as long as it takes, the writer ends the wait. True: stopped.
bool waitForKeyStore(const std::function<bool()> &finished)
{
    QWidget *host = QApplication::activeModalWidget();
    if (!host)
        host = QApplication::activeWindow();
    if (!host || !host->isVisible()) {
        host = nullptr; // (the key store's window has the keyboard: the program's own window, if it shows one)
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w->isVisible() && w->isWindow() && w->windowType() != Qt::Popup && w->windowType() != Qt::ToolTip && w->windowType() != Qt::SplashScreen
                && (!host || w->width() * w->height() > host->width() * host->height()))
                host = w;
    }
    QEventLoop loop;
    QTimer poll;
    poll.setInterval(40);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (finished())
            loop.quit();
    });
    poll.start();
    if (!host || host->width() < 200 || host->height() < 120) { // no window of the program's yet: nothing to stop it with
        loop.exec();
        return !finished();
    }
    QPointer<KeyStoreNote> note = new KeyStoreNote(host, &loop);
    loop.exec();
    const bool stopped = note && note->stopped;
    delete note.data();
    return stopped && !finished();
}

void connectWindow(MainWindow *window)
{
    crypto::KeyStore::setWaitHandler(waitForKeyStore);   // REST-5
    const QPointer<MainWindow> win(window);
    auto project = [win]() -> Project * { return win ? win->project() : nullptr; };
    crypto::ProjectSwitches &s = crypto::projectSwitches();
    s.projectOpen = [project] { return project() != nullptr; };
    s.isScrivenerProject = [project] {
        Project *p = project();
        return p && !p->scrivenerPath.isEmpty();
    };
    s.backupsEncrypted = [project] { return crypto::backupsEncrypted(project()); };
    s.projectEncrypted = [project] {
        Project *p = project();
        if (!p)
            return false;
        if (!pending().folder.isEmpty() && pending().folder == p->folderPath())
            return pending().on;
        return crypto::projectEncrypted(p);
    };
    s.setBackupsEncrypted = [project](bool on, QString *error) {
        Project *p = project();
        return p && crypto::setBackupsEncrypted(p, on, deviceRecipients(), error);
    };
    s.setProjectEncrypted = [win](bool on, QString *error) {
        Project *p = win ? win->project() : nullptr;
        if (!p)
            return false;
        QString reason;
        if (!canSwitchEncryption(win, p, &reason)) {
            if (error)
                *error = reason;
            return false;
        }
        const crypto::Recipients r = on ? deviceRecipients() : crypto::recipientsOf(p);
        if (on && !r.isComplete()) {
            if (error)
                *error = say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "The project needs the writer's key and the recovery key."));
            return false;
        }
        pending() = Pending{p->folderPath(), on};
        auto run = std::make_shared<std::function<void()>>();
        *run = [win, on, r, run] {
            if (!win)
                return;
            if (QApplication::activeModalWidget()) { // File > Options is still open
                QTimer::singleShot(200, win, *run);
                return;
            }
            pending() = Pending();
            QString err;
            if (!changeProjectEncryption(win, on, r, &err) && !err.isEmpty() && !QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                QMessageBox::warning(win, on ? say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Encrypt Project")) : say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Decrypt Project")), err);
        };
        QTimer::singleShot(0, win, *run);
        return true;
    };
    s.projectFolders = [project] {
        QStringList out;
        if (Project *p = project()) {
            out << p->folderPath();
            if (!p->scrivenerPath.isEmpty())
                out << p->scrivenerPath;
        }
        return out;
    };
    // Import Keys from the message of a key that is not here: File > Options > Encryption; true when a secret key came in
    crypto::setImportKeysHandler([](QWidget *parent, const QStringList &) {
        const QSet<QString> before = secretKeysHere();
        OptionsDialog::run(parent, [](OptionsDialog &d) { d.showSection(OptionsDialog::SEncryption); });
        return secretKeysHere() != before;
    });
}

} // namespace ui
} // namespace qb
