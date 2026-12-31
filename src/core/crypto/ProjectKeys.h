#pragma once
// A key for every project, and a key for every device (0.113.0). Before, the writer's one key opened everything that was ever encrypted with
// it, so whoever got it for one project could read all of them.
//
//   - The project key takes the place of the writer's key in crypto::Recipients, the project's own recovery key that of the recovery key:
//     the files of a project look as they always did (OpenPGP, to two keys), and everything that reads and writes them goes on as it is.
//   - Each device has a key of its own that it makes by itself. Its passphrase is random and lies in the system's key store (or behind the
//     Quillbinder PIN); nobody types it.
//   - What gives a device access is a small file: the project's secret key, encrypted to that device's key and signed by the device that
//     let it in. Letting a device in adds this file and touches nothing else. Taking access away needs a new project key, a new file for each
//     device that stays, and the project's files encrypted once more (collab/Reseal.h).
//   - The recovery key's secret part lies in the project, locked by six words that the program chooses, shows once and keeps nowhere. The
//     project's secret key is there as well, encrypted to the recovery key. So the words and one copy of the project (or one backup) are
//     enough for everything.
//
// The files, all of them plain (what is secret in them is encrypted), in the project's folder "keys", and each once more in "keys/copy":
//     project.json          the recovery key (public part, locked secret part), which project key counts, who was taken off
//     device-<16 hex>.json  the access of one device
// A project that has them says so in its marker ("projectKeys", version 2). A version before 0.113 finds none of its keys there: it says so
// and changes nothing.
//
// Whoever can write into the project's folder (a sync program's server, a NAS) must not be able to put a key of their own there: the next
// save would be encrypted to them. So nothing in these files counts by itself. The recovery key signs for the first device, and for one
// on which the words were typed; each of them signs for those it lets in (Grant). A device believes a file only when that line leads from the
// recovery key to the one that made the file, and it remembers the recovery key: it comes from the words, or from a device that this one knows
// (collab/).
//
// Each device keeps its access outside the project as well (a file in <key ring>/projects), so that a damaged folder "keys" locks nobody out, and
// so that the earlier keys of a project open its old backups.
#include "core/crypto/KeyStore.h"
#include "core/crypto/ProjectCrypto.h"

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>

namespace qb {
namespace crypto {
namespace projectkeys {

// ---- names
inline QString folderName() { return QStringLiteral("keys"); }
inline QString projectFileName() { return QStringLiteral("keys/project.json"); }
QString deviceFileName(const QString &fingerprint);
// a path relative to the project's folder that is one of these files (the two copies too)
bool isKeyFile(const QString &relativePath);

// what is to be written into a project's folder: relative path -> content (a null QByteArray: the file goes). Both copies are in it.
using Files = QMap<QString, QByteArray>;
// ... written there, the second copies first (a project that Live Sync does not share: there the host writes them with one commit)
bool writeFiles(const QString &projectFolder, const Files &files, QString *error = nullptr);

// ---- this device's key
struct DeviceKey {
    QString fingerprint; // "" none yet
    QByteArray publicKey;
};
DeviceKey deviceKey();
// Makes it when there is none (passphrase into the key store first, read back; then the key), and unlocks it. False with the reason: the key
// store does not answer, or has the passphrase no more (*lost: then only a new key helps, newDeviceKey(), and every project has to let this
// device in again).
bool readyDeviceKey(QString *error = nullptr, KeyStore::Status *store = nullptr, bool *lost = nullptr);
// The key store is waited for with an event loop, and what comes in meanwhile may want the device's key as well. It gets "not now" from the call
// above at once, and this says so: try again a moment later.
bool deviceKeyBusy();
bool newDeviceKey(QString *error = nullptr);
// A Quillbinder server has a key already, which its locks open and close (nas-server/): that one is its device key. lockProjects(): the locks close,
// and with them the keys of all projects that this device opened.
void setDeviceKey(const QString &fingerprint);
void lockProjects();
// the entry of this device: its name, and its id in Live Sync with the signature that ties the two keys together (collab/KeyAccess.h sets it when
// Live Sync starts; empty id: this device has no Live Sync). `prove`: that signature for a device key, which may be made only later
void setOwnCard(const QString &device, const QString &name, const std::function<QByteArray(const QString &fingerprint)> &prove);
ServerKey ownCard();

// ---- rights
enum class Right {
    None,
    Reader,  // somebody else's device
    LetsIn,  // ... that may let in others
    Own,     // one of the writer's own: lets in and takes away
    Server,  // a Quillbinder server that the project is on
};
QString rightWord(Right r); // as the files have it
bool mayGive(Right who, Right what);

struct Device {
    ServerKey card;
    Right right = Right::None;
    QString made; // when it was let in (UTC, ISO 8601)
    QString by;   // the name of the device that let it in ("" the words, or the device that encrypted the project)
    bool here = false;
};

// What the files of a project say. ok false: they are not there, damaged, or not signed as they should be (*why)
struct Info {
    bool ok = false;
    QString why;
    QString set;      // the id of these keys (a copy of the folder and a restored backup have the same)
    QString id;       // the project's short number, as its backups carry it: "K7T2M"
    QString current;  // the project key that counts
    QString recovery; // the recovery key
    QString sheet;    // "3F7A-21C0"
    QString sheetMade, sheetDevice;
    QList<Device> devices; // (checked: one whose file is not signed as it should be is left out)
    QStringList removed;   // the keys of devices that were taken off
    QStringList out;       // ... and the ids of those devices in Live Sync, as far as they are not in again with another key
    Right here = Right::None;
    const Device *find(const QString &fingerprint) const;
    const Device *byDevice(const QString &device) const;
};
Info read(const QString &projectFolder);
bool hasFiles(const QString &projectFolder);
QString sheetNumber(const QString &recoveryFingerprint);

// ---- a new project key
struct Created {
    bool ok = false;
    QString error;
    Recipients recipients;
    QString words; // six; shown once, kept nowhere
    QString sheet;
    QString set;
    Files files;
};
// `id`: the project's short number, `title`: for this device's own list. The keys are in this device's ring when it returns, and nothing is written
// into the project yet.
Created create(const QString &id, const QString &title);
// A project from before 0.113 is changed over: keys as create() makes them, for these devices as well, and with the signature of the writer's key that
// the project had until now (`writer`: its secret part is unlocked here). Every other device that knew the project with that key goes by it: nobody has to
// be let in again, and nothing is compared.
Created createFrom(const QString &writer, const QString &id, const QString &title, const QList<QPair<ServerKey, Right>> &others = {});

// ---- opening
// This device's access to the project: its keys are taken into the ring and unlocked. NoSecretKey: it has none (the words, or another device);
// NeedsPassphrase: it has, but the device's key cannot be used now (*why).
Access open(const QString &projectFolder, QString *why = nullptr);
// The keys of a project that this device had or has access to, found by the key ids of an encrypted file (a backup): unlocked when true
bool openForKeyIds(const QStringList &keyIds);

// ---- the words
// As somebody types them: spaces, capitals and line breaks do not matter. unknown: the words that are not in the program's list (a typing error)
QString normalWords(const QString &typed, QStringList *unknown = nullptr);
// Whether these are the words of the recovery key that is locked in this project file (nothing is changed)
bool wordsOpen(const QByteArray &projectFile, const QString &words);
QByteArray projectFileOf(const QString &projectFolder); // the good copy of keys/project.json (else what this device has of it)
struct Opened {
    bool ok = false;
    QString error;
    bool wrongWords = false;
    bool session = false; // open, but only for this run of the program: this device's key store does not answer (`error`), so nothing can be kept
    Files files; // this device's own access, to be written into the project: it is one of the writer's own from now on
};
Opened openWithWords(const QString &projectFolder, const QString &words, const QString &title = QString());
// For a backup: the words unlock the recovery key itself, in this ring (which is not the device's)
bool unlockRecovery(KeyRing &ring, const QByteArray &lockedKey, const QString &words, QString *fingerprint, QString *error = nullptr);

// For a readable copy of the project (core/DecryptCopy.h): the locked recovery key of a file keys/project.json (empty: it is none), and all keys that the project has
// and had, into the ring in which that recovery key was unlocked
QByteArray lockedKeyIn(const QByteArray &projectFile);
bool addProjectKeys(KeyRing &ring, const QByteArray &projectFile);

// ---- letting in and taking away (this device needs the right to, and the project open)
Files letIn(const QString &projectFolder, const ServerKey &card, Right right, QString *error = nullptr);
Files setRight(const QString &projectFolder, const QString &fingerprint, Right right, QString *error = nullptr);
// This device is one of the writer's own, and its entry does not name it as Live Sync does (the project was encrypted before Live Sync was switched on
// here, or the device has a new name): its entry anew. Empty: nothing to do
Files renewOwnCard(const QString &projectFolder, QString *error = nullptr);
struct Changed {
    bool ok = false;
    QString error;
    Recipients recipients; // for the marker
    Files files;
    QString words, sheet; // (new recovery words)
};
// The devices lose their access: a new project key, and the files for all who stay. Everything has to be encrypted once more after it.
Changed takeAway(const QString &projectFolder, const QStringList &fingerprints, QString *error = nullptr);
// A new recovery key with new words; the project key stays. Everything has to be encrypted once more after it. Nothing changes until the files are
// written (writeFiles); then open() takes them in, and setConfirmed() says that the writer has the sheet.
Changed newWords(const QString &projectFolder, QString *error = nullptr);
// Files, marker, and the encryption of the texts change one after the other. A change that was cut off between the first two (a crash, the power):
// not settled, and one of the owner's devices finishes it at the next opening with what settle() returns, as after takeAway(). (Cut off after the
// marker: crypto::finishConversion.)
// repair(): what this device can put back of the files when they are missing or damaged (one of the two copies, or the folder "keys").
Files repair(const QString &projectFolder);
bool isSettled(const QString &projectFolder);
Changed settle(const QString &projectFolder, QString *error = nullptr);
// This device was let in by another one that it knows (collab/: the two are paired, or their owners compared the digits): `granter` is that
// device's key. From now on the project's files count when they lead back to the same recovery key. `granter` empty: only for a project that this device
// has access to already (its key was changed, and here is the new one)
bool accept(const QByteArray &deviceFile, const QByteArray &projectFile, const QString &granter, const QString &title, QString *error = nullptr);
QString sealerOf(const QByteArray &deviceFile); // the key of the device that made this file
QByteArray accessFile(const QString &projectFolder, const QString &fingerprint); // the file of this device, the good copy of the two (empty: it has none)
// this device can open the project with these keys, as far as it knows (a record of it, for the device key that it has now)
bool hasAccess(const QString &set);
// For the host of Live Sync, which writes what other devices send (it may be a server that must not decide anything): these files may take the place
// of those in the project's folder. What they say is signed by a device that has the right to it, or by the recovery key.
//   Access   one device gets access, or another right (`fingerprint`, `right`)
//   Keys     everybody's files anew, by the device that sends them, one of the writer's own (`sender`: the key of that device); `marker`: the keys that the
//            project's files are to be encrypted to from now on (nullptr: as they are)
enum class Put { No, Access, Keys };
// ... and these may be the first keys of its own of a project from before 0.113: createFrom() made them on a device with the project's present key
// (`sender`: the key of that device; `marker`, `set`: what the project's marker says from then on)
bool mayChangeOver(const QString &projectFolder, const Files &files, const Recipients &marker, const QString &set, const QString &sender);
// This device knew the project with the key `writer`, and it was changed over: its access is among `files`, or in the project's folder. (True as well when
// it has the access already.)
bool acceptChangeOver(const QString &writer, const QByteArray &deviceFile, const QByteArray &projectFile, const QString &title, QString *error = nullptr);
// A shared project from before 0.113 on a device that does not host it: the key it is encrypted with, by its marker or, once the new marker has come, by the
// file that Live Sync keeps for it. With it open() takes this device's access from the folder by itself: the copy opens at every moment of the change.
QString keyBeforeFile(const QString &projectFolder);
QString keyBefore(const QString &projectFolder);
Put mayPut(const QString &projectFolder, const Files &files, const Recipients *marker, const QString &sender, QString *fingerprint = nullptr, Right *right = nullptr);

// ---- what this device keeps
struct Kept {
    QString set, id, title, folder;
    QString recovery, sheet, sheetMade, sheetDevice;
    QString confirmed; // when two of the words were typed ("": the sheet was never confirmed)
    QString tested;    // when all of them were typed last
    Right right = Right::None;
    QByteArray projectFile; // the locked recovery key with it
    // the project was changed over from the key it had before 0.113: the folder with the old version, for as long as the writer keeps it, and the day
    QString oldFolder, oldMade;
    // 0.115.0: the writer took the project off the list under File > Options > Encryption. Only the list goes by it: the access of this device stays, so
    // that the project and its backups open as before
    bool offList = false;
};
QList<Kept> kept();
Kept keptOf(const QString &set);
void setConfirmed(const QString &set);
void setTested(const QString &set);
void setPlace(const QString &set, const QString &title, const QString &folder);
void setOldVersion(const QString &set, const QString &folder); // ("": it was deleted)
void setOffList(const QString &set, bool off); // (opening the project puts it back on the list)
void forget(const QString &set);

// ---- for a backup: the recovery key as a file of its own (armored, locked by the words), and the text that says how to open the backup
QByteArray lockedRecoveryKey(const QString &projectFolder);
QString backupReadme(const QString &id, const QString &sheet, const QString &lockedBackupName, const QString &fontsFolder = {});
// The commands with which GnuPG alone decrypts every file of a project's folder into another one, for the shell of "windows" or "linux" (PowerShell, a terminal). They
// take the recovery key out of the folder, and ask for its words. In the README of every backup and in Help > Encryption of Projects
QString gpgCommands(const QString &system);
// the project's number in the name of its recovery key: "Quillbinder recovery key #K7T2M", since 0.114.0 with a hint in parentheses behind it
inline QString projectIdIn(const QString &keyName) { return keyName.section(QLatin1Char('#'), 1).section(QLatin1Char(' '), 0, 0); }
inline QString recoveryKeyName() { return QStringLiteral("recovery-key-locked.asc"); }
inline QString lockedBackupName() { return QStringLiteral("backup.zip.gpg"); }

} // namespace projectkeys
} // namespace crypto
} // namespace qb
