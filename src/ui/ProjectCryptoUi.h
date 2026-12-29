#pragma once
// The window's part of the encrypted project (0.99.0, item 113, part 2): the passphrase asked at an opening or a
// restore, the message for a key that is not on this device (with Import Keys), and turning the project's encryption
// on and off with a progress window. The switches themselves: core/crypto/ProjectCrypto.h.
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"

#include <QString>

#include <functional>
#include <memory>

class QWidget;

namespace qb {
class MainWindow;
class Project;
namespace ui {

// Makes the project folder openable on this device: nothing for a plain project; else the key store, then the passphrase
// asked (until it is right or the writer cancels), or the message that the key is not here with Import Keys (the
// handler of crypto::setImportKeysHandler). True: Project::open can read the folder. what: the action, for the
// dialogs' title ("Open Project", "Restore From Backup").
bool unlockForFolder(QWidget *parent, const QString &projectFolder, const QString &what);
// The same for a fingerprint (a backup's recipients): true when that key is unlocked now
// toSign (0.113.0): the key has to sign something, too, and that needs the passphrase once more when it was not kept
bool unlockKey(QWidget *parent, const QString &fingerprint, const QString &what, const QString &why, bool toSign = false);
// For an encrypted file (a backup "<name>.zip.gpg"): a key it is encrypted to is unlocked here now (asked as above), or
// the message that none of its keys is on this device (with Import Keys). True for a file that is not encrypted.
// 0.113.0: *words: the six words of the recovery sheet, when the writer had to type them (for backup::restore)
bool unlockForFile(QWidget *parent, const QString &file, const QString &what, QString *words = nullptr);
// A conversion of the folder that was cut off (crypto::ProjectSettings::converting) is finished with a progress window,
// when this device began it or the other one began it more than 15 minutes ago. False with *error when it could not be
// finished (the project still opens: both kinds of files are read).
// `shared`: Live Sync shares it: what is left of a change of its own keys is finished there (collab/KeyAccess.h), with the other devices
bool finishConversion(QWidget *parent, const QString &projectFolder, QString *error, bool shared = false);

// Switch 2 for the window's project: saves it, closes it, encrypts or decrypts its folder with a progress window, and
// opens it again (also when the conversion failed: it then opens in its mixed state, and the next opening finishes it).
// on: recipients must be complete. False with *error (nothing changed when the save or the close failed).
// 0.113.0: keys: the project's new keys, whose files are not in the project yet
bool changeProjectEncryption(MainWindow *window, bool on, const crypto::Recipients &recipients, QString *error, const crypto::projectkeys::Created *keys = nullptr);

// 0.113.0: keys for a project, with its recovery sheet: made, shown, and two of the words typed back. Nothing is written into the project. False
// with *error when the writer turned away or the keys could not be made. id: the project's short number (backup::projectId).
// make: how the keys are made (Change Over...: with the signature of the old key); not given: projectkeys::create
bool makeKeys(QWidget *parent, const QString &title, const QString &id, crypto::projectkeys::Created *out, QString *error,
              const std::function<crypto::projectkeys::Created()> &make = {});
// The window's project is saved and closed, `work` does something with its folder (with a progress window), and it is opened again: what work() said.
// *file: what is opened then.
bool withClosedProject(MainWindow *window, const QString &text, const std::function<bool(const crypto::Progress &, QString *file)> &work, QString *error);
// A copy of a project with keys of its own (Save As, a project from a template) gets keys and a recovery sheet of its own: whoever has access to one
// of the two has none to the other. False with *error when the writer turned away from the sheet, or when it failed: the copy is gone then.
bool ownKeysForCopy(QWidget *parent, std::unique_ptr<Project> &copy, QString *error);
// The window's project gets changed keys (a device was taken off, new words): saved, closed, encrypted once more, and opened again
bool changeProjectKeys(MainWindow *window, const crypto::projectkeys::Changed &change, QString *error);
// New Recovery Words... for the window's project: the new sheet, then changeProjectKeys()
bool newRecoveryWords(MainWindow *window, QString *error);
QString notConnected(); // a shared project, and the device that hosts it cannot be reached: its keys cannot be changed now
// this device's list of encrypted projects knows the project's title and place
void rememberPlace(Project *project);

// Connects File > Options > Encryption (enc3's core/crypto/ProjectSwitches.h) and Import Keys (crypto::setImportKeysHandler:
// File > Options > Encryption) to this window's project. The project gets keys of its own (0.113.0). Switch 2 is changed once no dialog is open any more (the page is applied while File >
// Options is open, and the conversion closes and opens the project); until then the switch shows the state asked for.
void connectWindow(MainWindow *window);
// the wait for the system's key store with "Stop waiting" (crypto::KeyStore::setWaitHandler); true: the writer stopped it
bool waitForKeyStore(const std::function<bool()> &finished);

} // namespace ui
} // namespace qb
