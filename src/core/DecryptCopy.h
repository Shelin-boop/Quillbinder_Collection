#pragma once
// Help > Encryption of Projects > Decrypt a Project... (0.113.0): a readable copy of an encrypted project or of an encrypted backup, for somebody who has the
// keys and wants the plain files. The writer chooses a folder or a file and a place for the copy; everything else is found here: the project in the folder (or the
// folder around it), which files are encrypted, and what opens them. The project itself is never changed.
//
// Keys, in this order: those of this device (nothing is typed); the six words of the recovery sheet, for a project with a key of its own; the key file and its
// passphrase, for a project from before 0.113. What is typed or chosen opens the files in a key ring of its own (crypto::KeyRing), which goes with it: this
// device has no more access to the project afterward than before.
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

namespace qb {
namespace crypto {
class KeyRing;
}
namespace decryptcopy {

struct Source {
    enum class Kind { Project, Backup };
    Kind kind = Kind::Project;
    QString path;             // the project's folder, or the backup's file
    QString title;            // the name of the folder, or of the backup's file
    QString id, sheet;        // "K7T2M", "3F7A-21C0" ("" for a project from before 0.113)
    QDateTime made;           // a backup: when
    bool words = false;       // the six words open it; else a key file and its passphrase
    QStringList keyIds;       // of the keys that open it
    QList<QByteArray> locked; // the recovery key, locked by the words (as often as it was found)
    QList<QByteArray> files;  // keys/project.json, which has the earlier keys of the project as well
};
// What a chosen folder or file holds: a project's folder, a folder or a file in it, a folder with projects or backups in it, or a backup's file. Projects come first,
// then the backups, the newest before the others. Empty: nothing that is encrypted, and *why says what was found.
QList<Source> find(const QString &chosen, QString *why = nullptr);

// This device has a key for it, which is unlocked now (its key store may be asked, and it may ask the writer)
bool deviceOpens(const Source &source);
// The six words, as they are typed. False with *why
bool openWithWords(crypto::KeyRing &ring, const Source &source, const QString &words, QString *why);
// A key file (.asc), or a folder with one ("Quillbinder Keys ..."), and its passphrase. False with *why
bool openWithKeyFile(crypto::KeyRing &ring, const Source &source, const QString &file, const QString &passphrase, QString *why);
// The folder with the keys that lies beside a project or a backup, when there is one ("": none)
QString keysBeside(const Source &source);

struct Result {
    bool ok = false;      // there is a copy (files that could not be decrypted are in `failed`)
    bool stopped = false;
    QString error;        // why there is none
    QString folder;       // the copy
    QString projectFile;  // what to open: the .qbx, or the .scriv folder
    int decrypted = 0, copied = 0;
    QStringList failed;   // "<file>: <reason>"
};
// Makes the copy in a new folder "<name> (decrypted)" inside `into`. own: the ring that openWith...() filled, or nullptr for this device's keys. It works beside the
// copy's place under another name, and the copy gets its name when it is complete. May run in a thread of its own. progress(done, total): false stops it.
Result make(const Source &source, const crypto::KeyRing *own, const QString &into, const std::function<bool(int done, int total)> &progress = {});
// While a copy is made, its folder has another name ("... (decrypted).part") and is noted in the program's work folder. What a program left that was ended in the
// middle (the power, a tablet that needs its memory) can be read by everybody, so it goes at the next start. Only a folder with the note's own mark in it is removed; the
// note of a folder that is not there now (its drive is somewhere else) is kept for 90 days. May run in a thread of its own.
void sweepLeftovers();
// The copy is a project of its own from now on: a title that says what it is, and backups of its own. Not in another thread. False with *why (it opens all the same)
bool settle(const Result &result, QString *why = nullptr);

} // namespace decryptcopy
} // namespace qb
