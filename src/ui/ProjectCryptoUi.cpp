// The window's part of the encrypted project (0.99.0, item 113, part 2): see ProjectCryptoUi.h.
#include "ui/ProjectCryptoUi.h"

#include "core/TestSwitches.h"

#include "core/Backup.h"
#include "core/PathSafety.h"
#include "core/Project.h"
#include "core/SaveBatch.h"
#include "core/SyncSafety.h"
#include "core/collab/KeyAccess.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/ProjectSwitches.h"
#include "ui/ChangeOver.h"
#include "ui/LiveSyncControl.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/ProjectAccess.h"
#include "ui/RecoverySheet.h"
#include "ui/SecretPlace.h"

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

namespace pk = crypto::projectkeys;

namespace {
QString say(const char *text) { return QCoreApplication::translate("qb::ui::ProjectCrypto", text); }

// 0.113.0: "" when the words opened something, else what the writer reads below them
QString wordsAnswer(bool ok, bool wrong, const QString &error, const QString &sheet)
{
    if (ok)
        return QString();
    if (wrong || error.isEmpty())
        return say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "These are not the words of sheet %1. Compare the number on your sheet, and each word.")).arg(sheet);
    return error;
}

// the project in this folder is shared, and Live Sync can put a change of its keys into it now
collab::KeyAccess *sharedKeys(const QString &folder, QString *uuid)
{
    livesync::LiveSyncControl &c = livesync::liveSyncControl();
    *uuid = c.model() ? c.model()->projectOfFolder(folder).uuid : QString();
    return !uuid->isEmpty() && c.keys() && c.keys()->canChange(*uuid) ? c.keys() : nullptr;
}

// 0.113.0: the six words of the project's recovery sheet, for a device that has no access to it: it has from now on
bool wordsForFolder(QWidget *parent, const QString &folder, const QString &what, const QString &text)
{
    const QString sheet = pk::sheetNumber(crypto::settingsOf(folder).recipients.recovery);
    pk::Opened o;
    if (!sheetui::askWords(parent, what, text, sheet, say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Open the Project")), [&](const QString &words) {
            o = pk::openWithWords(folder, words, QFileInfo(folder).completeBaseName());
            return wordsAnswer(o.ok, o.wrongWords, o.error, sheet);
        }))
        return false;
    QString why;
    // (its access lies in the project, too, so that the others see it in the list; this device keeps it in any case)
    if (o.session)
        why = say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "The project is open until Quillbinder is closed. Then the words are asked for again, because this device cannot keep its access: %1")).arg(o.error);
    else if (QString uuid; collab::KeyAccess *k = sharedKeys(folder, &uuid)) // (Live Sync puts it in, with a commit of the host)
        k->put(uuid, o.files, nullptr, &why);
    else if (!pk::writeFiles(folder, o.files, &why))
        why = say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "This device opens the project from now on, but its access could not be written into the project's folder: %1")).arg(why);
    if (!why.isEmpty() && !QB_TEST_ENV_SET("QB_NO_DIALOGS")) {
        QMessageBox box(QMessageBox::Warning, what, why, QMessageBox::Ok, parent);
        box.setObjectName(QStringLiteral("wordsNote"));
        box.exec();
    }
    return true;
}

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

bool unlockKey(QWidget *parent, const QString &fingerprint, const QString &what, const QString &why, bool toSign)
{
    if (toSign && crypto::unlockToSignWithKept(fingerprint))
        return true;

    crypto::KeyInfo info;
    {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        info = crypto::KeyRing::device().key(fingerprint);
        if (info.unlocked && !toSign)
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
        crypto::Error e = crypto::unlockAndRememberAsync(fingerprint, p, QCoreApplication::instance());
        if (e == crypto::Error::None && toSign) {
            std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
            e = crypto::KeyRing::device().unlockToSign(fingerprint, p);
        }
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
        case crypto::Access::NeedsDeviceKey: { // 0.113.0: the key store does not answer: once more, or the words
            QMessageBox box(QMessageBox::Warning, what, crypto::accessText(a, projectFolder), QMessageBox::NoButton, parent);
            box.setObjectName(QStringLiteral("deviceKeyUnavailable"));
            QPushButton *again = box.addButton(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Try Again")), QMessageBox::AcceptRole);
            QPushButton *words = box.addButton(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Type the Words...")), QMessageBox::ActionRole);
            box.addButton(QMessageBox::Cancel);
            box.exec();
            if (box.clickedButton() == words)
                return wordsForFolder(parent, projectFolder, what, say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "The words of the project's recovery sheet open it without this device's key.")));
            if (box.clickedButton() != again)
                return false;
            round = 0;
            break;
        }
        case crypto::Access::NoSecretKey:
            if (!crypto::settingsOf(projectFolder).keySet.isEmpty()) // 0.113.0: no key can be imported; the words, or another device
                return wordsForFolder(parent, projectFolder, what, crypto::accessText(a, projectFolder));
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

bool unlockForFile(QWidget *parent, const QString &file, const QString &what, QString *words)
{
    // 0.113.0: the backup of a project with a key of its own: this device has access, or the words of the sheet open it
    if (const backup::Locked l = backup::lockedBackup(file); l.is) {
        if (pk::openForKeyIds(l.keyIds))
            return true;
        const QString text = say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "%1 is encrypted, and this device has no access to its project (#%2). The six words of the project's recovery sheet open it. "
                                                   "The restored project then opens on this device by itself."))
                                 .arg(QFileInfo(file).fileName(), l.id);
        return sheetui::askWords(parent, what, text, l.sheet, say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Restore")), [&](const QString &typed) {
            crypto::KeyRing ring;
            QString why;
            if (!pk::unlockRecovery(ring, l.recoveryKey, typed, nullptr, &why))
                return wordsAnswer(false, true, why, l.sheet);
            if (words)
                *words = typed;
            return QString();
        });
    }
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

bool finishConversion(QWidget *parent, const QString &projectFolder, QString *error, bool shared)
{
    if (const crypto::ProjectSettings s = crypto::settingsOf(projectFolder); shared && !s.keySet.isEmpty() && s.converting.isEmpty())
        return true;
    const crypto::ProjectSettings s = crypto::settingsOf(projectFolder);
    // (0.113.0: a project with keys of its own is looked at each time: their files may need this device)
    if (s.converting.isEmpty() && s.keySet.isEmpty())
        return true;
    const QDateTime since = QDateTime::fromString(s.convertingSince, Qt::ISODate);
    const bool mine = syncsafe::fromHere(s.convertingDevice, since);
    if (!s.converting.isEmpty() && !mine && since.isValid() && since.secsTo(QDateTime::currentDateTimeUtc()) < savebatch::kOtherSaveWait)
        return true; // another computer is at it (its files may still be arriving): it finishes it
    // a change-over from the key of before 0.113 that was cut off: what is not done yet opens with that key alone
    if (s.converting == QLatin1String("renew") && crypto::KeyRing::device().hasSecret(s.before.writer) && !crypto::unlockedHere(s.before) && !crypto::unlockWithKept(s.before.writer)
        && !unlockKey(parent, s.before.writer, say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Change Over")),
                      say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "This project was being changed over to a key of its own when that was cut off. Some of its files still need your old key: enter its passphrase, and Quillbinder finishes the change.")))) {
        if (error)
            *error = crypto::errorText(crypto::Error::Locked);
        return false;
    }
    QProgressDialog dlg(s.converting != QLatin1String("decrypt") ? say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Encrypting the project's files..."))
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

bool makeKeys(QWidget *parent, const QString &title, const QString &id, pk::Created *out, QString *error, const std::function<pk::Created()> &make)
{
    const auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    // the first secret of this device: where it is kept is the writer's choice
    if (!secretplace::ask(parent))
        return fail(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Nothing was encrypted, because no place was chosen for this device's key.")));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    *out = make ? make() : pk::create(id, title);
    QApplication::restoreOverrideCursor();
    if (!out->ok)
        return fail(out->error);
    sheetui::Sheet s;
    s.title = title;
    s.id = id;
    s.number = out->sheet;
    s.words = out->words;
    s.device = pk::ownCard().name;
    s.date = QDate::currentDate().toString(Qt::ISODate);
    const bool ok = sheetui::confirm(parent, s);
    out->words.clear();
    if (!ok) {
        pk::forget(out->set);
        *out = pk::Created();
        return fail(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Nothing was encrypted, because the recovery sheet was not finished.")));
    }
    pk::setConfirmed(out->set);
    return true;
}

// saves and closes the window's project, does something with its folder behind a progress window, and opens it again (also when it failed: it
// opens in whatever state it is in, and the next opening finishes what is left)
bool withClosedProject(MainWindow *window, const QString &text, const std::function<bool(const crypto::Progress &, QString *file)> &work, QString *error)
{
    Project *p = window->project();
    if (!p->save(error))
        return false;
    QString file = p->indexPath();
    if (!window->closeProject()) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "The project could not be closed, so its files were not converted."));
        return false;
    }
    bool ok = false;
    {
        QProgressDialog dlg(text, say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Stop")), 0, 100, window);
        dlg.setObjectName(QStringLiteral("encryptionProgress"));
        dlg.setWindowModality(Qt::WindowModal);
        dlg.setMinimumDuration(300);
        ok = work(
            [&dlg](int done, int total) {
                dlg.setMaximum(qMax(1, total));
                dlg.setValue(done);
                QApplication::processEvents();
                return !dlg.wasCanceled();
            },
            &file);
        dlg.reset();
    }
    window->openProject(file);
    return ok;
}

bool ownKeysForCopy(QWidget *parent, std::unique_ptr<Project> &copy, QString *error)
{
    if (!copy || crypto::settingsOf(copy->folderPath()).keySet.isEmpty())
        return true;
    const QString folder = copy->folderPath(), index = copy->indexPath(), scriv = copy->scrivenerPath;
    pk::Created keys;
    const auto drop = [&] { // (the copy was made a moment ago, and nothing else is in it)
        copy.reset();
        pathsafety::removeTree(folder);
        if (!scriv.isEmpty())
            pathsafety::removeTree(scriv);
        return false;
    };
    if (!makeKeys(parent, copy->title(), backup::projectId(copy.get()), &keys, error))
        return drop();
    const bool closed = crypto::projectEncrypted(copy.get());
    if (closed)
        copy.reset();
    bool ok = false;
    {
        QProgressDialog dlg(say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Encrypting the project's files with the new key...")), QString(), 0, 100, parent);
        dlg.setObjectName(QStringLiteral("encryptionProgress"));
        dlg.setWindowModality(Qt::WindowModal);
        dlg.setMinimumDuration(300);
        ok = crypto::changeKeys(folder, keys.recipients, keys.files,
                                [&dlg](int done, int total) {
                                    dlg.setMaximum(qMax(1, total));
                                    dlg.setValue(done);
                                    QApplication::processEvents();
                                    return true;
                                },
                                error, keys.set);
        dlg.reset();
    }
    if (!ok) {
        pk::forget(keys.set);
        return drop();
    }
    if (closed)
        copy = Project::open(index, error);
    return copy != nullptr;
}

bool changeProjectKeys(MainWindow *window, const pk::Changed &change, QString *error)
{
    Project *p = window ? window->project() : nullptr;
    if (!p || !change.ok) {
        if (error)
            *error = change.error;
        return false;
    }
    if (QString reason; window->liveSyncShared(p->indexPath()) && !canSwitchEncryption(window, p, &reason)) {
        if (error)
            *error = reason;
        return false;
    }
    const QString folder = p->folderPath();
    return withClosedProject(window, say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Encrypting the project's files with the new key...")),
                             [&](const crypto::Progress &progress, QString *) { return crypto::changeKeys(folder, change.recipients, change.files, progress, error); }, error);
}

QString notConnected()
{
    return say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "This project is shared with Live Sync, and this device is not connected to the device that hosts it. Try again when it is. Nothing was changed."));
}

// new words of a shared project: the writer has the sheet already, and it counts as soon as the project has them
static void watchNewWords(MainWindow *window, collab::KeyAccess *k, const QString &uuid, const QString &folder, const QString &sheet, const QString &before)
{
    auto *watch = new QTimer(window);
    watch->setInterval(500);
    auto rounds = std::make_shared<int>(0);
    QObject::connect(k, &collab::KeyAccess::changed, watch, [window, watch, uuid, before](const QString &u, bool ok, const QString &why) {
        if (u != uuid || ok)
            return;
        watch->deleteLater();
        if (!QB_TEST_ENV_SET("QB_NO_DIALOGS"))
            QMessageBox::warning(window, say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "New Recovery Words")),
                                 why + QStringLiteral("\n\n") + say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "The old sheet (%1) stays the right one as long as the list in File > Options > Encryption shows its number.")).arg(before));
    });
    QObject::connect(watch, &QTimer::timeout, watch, [watch, folder, sheet, rounds] {
        if (const pk::Info i = pk::read(folder); i.ok && i.sheet == sheet && pk::keptOf(i.set).sheet == sheet) {
            pk::setConfirmed(i.set);
            watch->deleteLater();
        } else if (++*rounds > 600) {
            watch->deleteLater();
        }
    });
    watch->start();
}

bool newRecoveryWords(MainWindow *window, QString *error)
{
    Project *p = window ? window->project() : nullptr;
    if (!p)
        return false;
    const QString folder = p->folderPath();
    if (QString uuid; window->liveSyncShared(p->indexPath()) && !sharedKeys(folder, &uuid)) {
        if (error)
            *error = notConnected();
        return false;
    }
    if (!unlockForFolder(window, folder, say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "New Recovery Words"))))
        return false;
    const pk::Info now = pk::read(folder);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    pk::Changed c = pk::newWords(folder, error);
    QApplication::restoreOverrideCursor();
    if (!c.ok)
        return false;
    sheetui::Sheet s;
    s.title = p->title();
    s.id = now.id;
    s.number = c.sheet;
    s.words = c.words;
    s.device = pk::ownCard().name;
    s.date = QDate::currentDate().toString(Qt::ISODate);
    s.replaces = now.sheet;
    const bool ok = sheetui::confirm(window, s);
    c.words.clear();
    if (!ok) {
        if (error)
            *error = say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Nothing was changed: the old sheet (%1) stays the right one.")).arg(now.sheet);
        return false;
    }
    if (window->liveSyncShared(p->indexPath())) {
        // the device that hosts the project puts them in, and encrypts the files once more while everybody goes on writing
        QString uuid;
        collab::KeyAccess *k = sharedKeys(folder, &uuid);
        if (!k) {
            if (error)
                *error = notConnected();
            return false;
        }
        watchNewWords(window, k, uuid, folder, c.sheet, now.sheet);
        return k->put(uuid, c.files, &c.recipients, error);
    }
    if (!changeProjectKeys(window, c, error))
        return false;
    pk::setConfirmed(now.set);
    return true;
}

bool changeProjectEncryption(MainWindow *window, bool on, const crypto::Recipients &recipients, QString *error, const pk::Created *keys)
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
    const bool scrivenerFormat = !p->scrivenerPath.isEmpty();
    return withClosedProject(
        window, on ? say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Encrypting the project's files...")) : say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Decrypting the project's files...")),
        [&](const crypto::Progress &progress, QString *file) {
            if (!on)
                return crypto::decryptFolder(folder, progress, error);
            // 0.113.0: the project's own keys: new ones, or those that its backups have already
            const crypto::ProjectSettings now = crypto::settingsOf(folder);
            if (keys && !pk::writeFiles(folder, keys->files, error))
                return false;
            if (!crypto::encryptFolder(folder, recipients, progress, error, keys ? keys->set : recipients == now.recipients ? now.keySet : QString()))
                return false;
            // 0.109.0 (the audit of 2026-12-18, item 397): the project file of an encrypted project does not carry its title in its name
            // ("project.qbx"; the program finds it by its folder); the folder keeps the name the writer gave it
            const QString neutral = QDir(folder).filePath(QStringLiteral("project.qbx"));
            if (!scrivenerFormat && QFileInfo(*file).fileName() != QLatin1String("project.qbx") && !QFileInfo::exists(neutral) && QFile::rename(*file, neutral))
                *file = neutral;
            return true;
        },
        error);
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

// runs it once no dialog is open any more (File > Options is, when the writer asks for it there)
void whenFree(const QPointer<MainWindow> &win, const std::function<void()> &job)
{
    auto run = std::make_shared<std::function<void()>>();
    *run = [win, job, run] {
        if (!win)
            return;
        if (QApplication::activeModalWidget()) {
            QTimer::singleShot(200, win, *run);
            return;
        }
        job();
    };
    QTimer::singleShot(0, win, *run);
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

void rememberPlace(Project *p)
{
    if (!p)
        return;
    if (const QString set = crypto::settingsOf(p->folderPath()).keySet; !set.isEmpty())
    {
        pk::setPlace(set, p->title(), p->scrivenerPath.isEmpty() ? p->folderPath() : p->scrivenerPath);
        pk::setOffList(set, false);
    }
}

void connectWindow(MainWindow *window)
{
    rememberPlace(window->project()); // 0.113.0: for the list of the encrypted projects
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
    // 0.113.0: the keys that the project has of its own already (its backups are encrypted, or were), and that this device opens
    auto ownKeys = [](Project *p, crypto::Recipients *r, QString *set) {
        const crypto::ProjectSettings now = crypto::settingsOf(p->folderPath());
        if (now.keySet.isEmpty() || pk::open(p->folderPath()) != crypto::Access::Ready)
            return false;
        *r = now.recipients;
        *set = now.keySet;
        return true;
    };
    s.setBackupsEncrypted = [project, ownKeys](bool on, QString *error) {
        Project *p = project();
        if (!p)
            return false;
        if (!on || crypto::projectEncrypted(p))
            return crypto::setBackupsEncrypted(p, on, {}, error);
        crypto::Recipients r;
        QString set;
        if (ownKeys(p, &r, &set))
            return crypto::setBackupsEncrypted(p, true, r, error, set);
        pk::Created keys;
        return makeKeys(QApplication::activeModalWidget(), p->title(), backup::projectId(p), &keys, error) && pk::writeFiles(p->folderPath(), keys.files, error)
               && crypto::setBackupsEncrypted(p, true, keys.recipients, error, keys.set) && (rememberPlace(p), true);
    };
    s.setProjectEncrypted = [win, ownKeys](bool on, QString *error) {
        Project *p = win ? win->project() : nullptr;
        if (!p)
            return false;
        QString reason;
        if (!canSwitchEncryption(win, p, &reason)) {
            if (error)
                *error = reason;
            return false;
        }
        crypto::Recipients r;
        std::shared_ptr<pk::Created> keys;
        if (QString set; !on)
            r = crypto::recipientsOf(p);
        else if (!ownKeys(p, &r, &set)) {
            keys = std::make_shared<pk::Created>();
            QWidget *over = QApplication::activeModalWidget();
            if (!makeKeys(over ? over : win.data(), p->title(), backup::projectId(p), keys.get(), error))
                return false;
            r = keys->recipients;
        }
        pending() = Pending{p->folderPath(), on};
        whenFree(win, [win, on, r, keys] {
            pending() = Pending();
            QString err;
            if (!changeProjectEncryption(win, on, r, &err, keys.get()) && !err.isEmpty() && !QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                QMessageBox::warning(win, on ? say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Encrypt Project")) : say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "Decrypt Project")), err);
        });
        return true;
    };
    s.newWords = [win] {
        whenFree(win, [win] {
            QString err;
            if (win->project() && !newRecoveryWords(win, &err) && !err.isEmpty() && !QB_TEST_ENV_SET("QB_NO_DIALOGS"))
                QMessageBox::information(win, say(QT_TRANSLATE_NOOP("qb::ui::ProjectCrypto", "New Recovery Words")), err);
        });
    };
    s.fromBefore = [project] { return changeover::isWanted(project()); };
    s.changeOver = [win] {
        whenFree(win, [win] {
            if (win->project())
                changeover::run(win);
        });
    };
    s.showAccess = [win] {
        whenFree(win, [win] {
            if (win->project())
                accessui::run(win);
        });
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
