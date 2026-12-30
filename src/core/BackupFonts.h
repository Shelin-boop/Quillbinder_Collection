#pragma once
// 0.114.0: the fonts of a project lie once beside its backups, and not in every one of them.
//
// A shared project carries the font files its texts need (fonts/, ui/ProjectFonts.h): 17 MB of them in a novel of 3 MB, in every backup again. A
// backup into the backup folder leaves them out now and says so. They lie in one folder per project, beside the backups:
//
//     Quillbinder fonts #K7T2M/              the ID of the backups' names (Backup.h), so a project that gets another title keeps it
//         <SHA-256 of the file's bytes>.ttf  each font once, byte for byte as it lies in the project: encrypted in an encrypted project
//         README.txt
//
// What a backup leaves out stands in the comment of its ZIP file (fontList), which the versions before pass over; so it can be read without a
// key, also of an encrypted backup of 0.113 and later. Versions before 0.114 open such a backup as ever; its texts are whole, and they
// show in another font where the font is not on the device. Their clean-up looks at files named as backups only and never at this folder.
//
// The rules:
//  - A font is left out of a backup only when it was found in the folder, whole, just before (store). In any trouble (the folder is out of reach,
//    its drive is nearly full, a font there is damaged and cannot be replaced) the fonts are in the backup, as before 0.114.
//  - A backup for a place of its own (Back Up To...), and one that waits in the work folder, has its fonts inside: it may never see the folder.
//  - A font goes only when no backup of the project needs it (unneeded). In doubt it stays.
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <atomic>

namespace qb {
namespace backup {
namespace fonts {

struct Font {
    QString file;         // its name in the folder: "<64 hex digits>.ttf"
    QString path;         // its name in the ZIP file of the project: "<project>/fonts/<32 hex digits>.ttf" ("" where that is not told)
    qint64 size = -1;     // its bytes, as they lie in the project
    QStringList families; // what a text calls it ("" when it could not be read: a locked project)
};

// "Quillbinder fonts #K7T2M"
QString folderName(const QString &projectId);
bool isFolderName(const QString &name, QString *projectId = nullptr);
// "<64 hex digits>.<ttf|otf|ttc|otc>"
bool isStoredName(const QString &file);

struct List {
    enum class State {
        Inside, // the backup has all its fonts inside (or there are none), as every backup of the versions before 0.114
        Beside, // `fonts` lie in `folder` beside it
        Unknown // it cannot be told: the file is not whole, or an encrypted backup of the kind before 0.113 (".zip.gpg")
    };
    State state = State::Unknown;
    QString folder;
    QList<Font> fonts;
};
// What a backup leaves out, read from its file (its last bytes only). An encrypted backup names the files alone here; the rest is in the comment of
// the ZIP file inside it
List listOf(const QString &backupFile);
List fromComment(const QByteArray &comment);
// withPaths false: for the ZIP file around an encrypted backup. Empty: it does not fit into a comment
QByteArray toComment(const List &list, bool withPaths);

// Puts the fonts of a project folder into the folder beside the backups in `backupFolder`, those that are not there yet, and looks after those that
// are: by size and time every time, by their content when that changed, and once a month. True when every font in *list is there, whole. `place`:
// what the names in the ZIP file begin with ("My Novel"). noteFile: what this device knows of the folder. encrypted: for the README.
// Files in fonts/ that are no fonts by their name are not touched: they stay in the backup.
bool store(const QString &projectFolder, const QString &place, const QString &backupFolder, const QString &projectId, const QString &noteFile,
           bool encrypted, List *list, QString *why, const std::atomic<bool> *cancel = nullptr);
// Whether every font of the list is there, by its size (a last look, after the backup is in its place)
bool allThere(const QString &backupFolder, const List &list);
// the bytes of the fonts that store() would look after
qint64 sizeIn(const QString &projectFolder);

// Where a font of a backup is now, whole (its content is checked): in the folder beside the backup, or in one of the others. "" when nowhere
QString find(const Font &font, const QString &folderName, const QStringList &backupFolders);
struct Back {
    int put = 0;
    QStringList missing; // the families (or the file, where they are not known)
    QStringList failed;  // "<file>: <reason>": found, but it could not be written
};
// A restored backup gets its fonts again. `into`: the folder that the ZIP file was unpacked into
Back bringBack(const List &list, const QString &into, const QStringList &backupFolders);
// for a message: which fonts are missing, and that no text is ("" when none is)
QString missingText(const Back &back, const QString &folderName);

// The fonts of the folder that no backup of this project in `backupFolder` needs: full paths. Every file there with the project's ID in its name counts, by
// whatever device and version it was made, also the copies that a sync program makes. Empty with *why when one of them cannot be read. A font that
// is not older than kYoungDays stays: the backup that needs it may be on its way from another device.
constexpr int kYoungDays = 30;
// `inUse`: the names of those that are known to be needed (the backups are not read when there are no others).
QStringList unneeded(const QString &backupFolder, const QString &projectId, QString *why = nullptr, const QSet<QString> &inUse = {});
// ... and takes them away. How many went; a folder with nothing left but its README goes as well
int cleanUp(const QString &backupFolder, const QString &projectId, const QSet<QString> &inUse = {});

} // namespace fonts
} // namespace backup
} // namespace qb
