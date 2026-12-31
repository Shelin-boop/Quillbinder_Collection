#pragma once
#include "core/Signing.h"
// Packages (.qbpkg), add-ons and installed program versions.
//
// A package is a ZIP file:
//
//   manifest.json          what it is (see Manifest)
//   payload/...            the files, listed with SHA-256 sums in the manifest
//   packages/*.qbpkg       only in bundles: the packages to install together
//
// Kinds:
//   "addon"   content and plugins, installed to <data>/addons/<id>/
//             payload sub-folders by convention:
//               themes/*.json  layouts/*.json  scripts/*.json  templates/*.zip  compile-formats/*.json
//               plugins/*.json|*.so|*.dll  dictionaries/*.aff|*.dic
//   "core"    a newer program binary that runs on the libraries of the
//             AppImage, installed to <data>/core/<version>/ (see Launcher.h)
//   "bundle"  several packages installed in one step
//
// <data> is ~/.local/share/<AppName> (Windows: %LOCALAPPDATA%\<AppName>).

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QHash>
#include <QString>
#include <functional>
#include <QStringList>

namespace qb {
namespace addons {

struct FileEntry {
    QString path;        // relative to payload/
    QByteArray sha256;   // hex
    qint64 size = 0;
    bool executable = false;
};

struct Manifest {
    int format = 1;
    QString id;          // lower case, e.g. "themes-nordic"; core packages use "core"
    QString name;
    QString version;     // 1.2 or 1.2.3
    QString kind;        // addon | core | bundle
    QString description;
    QString author;
    QStringList whatsNew;
    QStringList details; // 0.94.0: the technical lines (libraries, runtime), shown under "Details" (collapsed) in the install window
    QString minApp;      // add-on: lowest program version that can use it
    QString runtime;     // core: runtime (library set) it was built for
    QString binary;      // core: name of the program file inside payload/
    QString platform;    // add-on with libraries: the system they were built for ("linux-x86_64",
                         // "windows-x64"; port, W2). Empty: no libraries, or a Linux package made before W2.
    QList<FileEntry> files;
    QStringList packages; // bundle: file names inside packages/

    QJsonObject toJson() const;
    static Manifest fromJson(const QJsonObject &o);
};

// Result of looking at a package file before installing it.
struct PackageInfo {
    Manifest manifest;
    QList<PackageInfo> nested;  // bundle contents
    QStringList provides;       // readable summary: "2 themes", "1 project template"
    QString error;              // not empty: the package cannot be installed
    QString note;               // e.g. "replaces version 1.0"
    bool skip = false;          // in a bundle: a program update the program already contains (W3), left out
    // 0.65.0 (audit F12): the signature of the package's description (a bundle has none of its own)
    signing::State signature = signing::State::Unsigned;
    // 0.91.3: signed through an add-on key: the name its certificate gives ("" for the release key or none)
    QString signer;
    bool isValid() const { return error.isEmpty(); }
    // signed with a key the program trusts (a bundle: every part that is installed)
    bool trusted() const;
    // a program update is in it (one that is installed)
    bool hasProgramUpdate() const;
};

// What to do with packages that are not signed by the project (0.65.0, audit F12). A package whose signature
// does not match is never installed.
enum class Unsigned {
    Refuse,      // the command line without --allow-unsigned
    AllowAddons, // the window, after its warning: add-ons yes, program updates no
    AllowAll,    // the command line with --allow-unsigned, the add-ons that come with the full version
};
// "" when the package may be installed under the policy; else why not (for the writer)
QString trustProblem(const PackageInfo &info, Unsigned policy);

// 0.94.0: the add-on's name from its manifest ("Media Playback"), read without unpacking the package; the file's
// name without ".qbpkg" when the manifest cannot be read
QString packageDisplayName(const QString &file);
PackageInfo inspect(const QString &file);
PackageInfo inspect(const QByteArray &data);

// Installs a package (add-on, program update or bundle). log receives one
// line per installed part.
bool install(const QString &file, QStringList *log, QString *error, bool *restartNeeded,
             Unsigned policy = Unsigned::AllowAddons);

// The full version for Windows (port, W3): installs every package (*.qbpkg) in dir, once per program
// version, as the start script of the full AppImage does on Linux. The marker
// <data>/full-addons-installed-<version> is written when all of them installed. Returns false when
// one failed (error names it); true when all installed, the marker existed or dir holds none.
// 0.94.0: progress (done packages, all packages, the name of the one that begins; bytes of the finished ones) for the
// window of the Linux full AppImage; installBundledDue() tells whether there is anything to do (and how much).
bool installBundled(const QString &dir, QStringList *log, QString *error,
                    const std::function<void(int done, int total, const QString &name, qint64 doneBytes)> &progress = nullptr);
bool installBundledDue(const QString &dir, int *count = nullptr, qint64 *bytes = nullptr);

// 0.100.0 (item 145): the official add-ons that are parts of the program (every official add-on but "Transcription Model",
// "Extra Video and Audio Formats", the engine packages and the spelling dictionaries). The AppImage carries their
// packages in usr/share/<id>/builtin-addons/ and a program update in builtin-addons/ beside its program file (Windows:
// beside the program; Android: the APK's assets, a later part). They are installed once per program version, before the
// plugins load: a part that is installed already in this or a newer version is left alone, an older one (a 0.99.0
// add-on of the same id) is replaced, and a part the writer switched off stays switched off. They count as signed by
// the program (the AppImage or the program update that carries them is signed).
QStringList builtinIds();
bool isBuiltin(const QString &id);
// the folders of this program that hold such packages (those that exist)
QStringList builtinFolders();
bool installBuiltinDue(const QString &dir, int *count = nullptr, qint64 *bytes = nullptr);
// the program's own set of parts for the version that runs: every part of the folder is there with the folder's files, also when
// the installed one is newer (the way back to an older program version) (audit BUILTIN-11); due again when another version's set is installed
bool installBuiltin(const QString &dir, QStringList *log, QString *error,
                    const std::function<void(int done, int total, const QString &name, qint64 doneBytes)> &progress = nullptr);
// the pre-run of an AppImage (audit BUILTIN-2): fills in what is missing or older; a newer part of a program update stays
bool installBuiltinFill(const QString &dir, QStringList *log, QString *error,
                        const std::function<void(int done, int total, const QString &name, qint64 doneBytes)> &progress = nullptr);
// 0.100.0 (audit BUILTIN-4): looks at the files of these parts again and installs those that are damaged or missing
bool repairBuiltin(QStringList *log, QString *error);

// 0.114.0 (cleanup of old options): the engines (AI, Handwriting, Small Voices), "Extra Video and Audio Formats" and "Transcription
// Model" are parts of the program, too. They come with it since 0.107.0, but until 0.113 they stood in the list as add-ons that could
// be removed, and nothing brought a removed or damaged engine back. They have a folder of their own in the program ("full-addons",
// installBundled() above): each is switched off with its tick, none can be removed, and a missing or damaged one is put back at the
// next start, or when a page needs it, from that folder, without a connection.
QStringList bundledIds();
bool isBundled(const QString &id);
// The folder that holds their packages ("" when this program has none). The ONE place that differs from system to system (Android: a
// folder of the APK, "assets:/full-addons", which QFile reads); the test switch QB_BUNDLED_ADDONS names another.
QString bundledFolder();
// the package of a part there, found by the id in its manifest, in the APK by the file's name ("" when it is not there)
QString bundledPackage(const QString &id);
// an add-on is installed and every one of its files is there with its size
bool isIntact(const QString &id);
// the parts of that folder that are missing or damaged; bundledDue(): the ones a start puts back (not after two failures in a row)
QStringList bundledMissing();
QStringList bundledDue();
bool putBundledBack(const QStringList &ids, QStringList *log, QString *error,
                    const std::function<void(int done, int total, const QString &name, qint64 doneBytes)> &progress = nullptr);
// "Repair Parts": all of them, builtinIds() and bundledIds()
bool canRepairParts();
bool repairParts(QStringList *log, QString *error);
// a part of the program in the full sense: it was installed from the program's own folder (not an add-on of the same id that
// someone installed from a file, audit BUILTIN-10); only such a part is listed as one and cannot be removed
bool isPart(const QString &id);
// leaves a notice about a problem for the next window (0.114.0: a problem only; the news that parts came with an update went)
void addStartNotice(const QString &text);
// removes the packed copies of the parts from the program versions that are neither running, active nor the one to go back to (BUILTIN-12)
void pruneOldPartCopies();
// 0.114.0: removes the program versions of the small updates up to 0.106 (<data>/core/<version>) that are not newer than the program that
// runs: since 0.107.0 a version is one complete file, so none of them can ever start again. Program files only. Returns the versions.
QStringList pruneOldVersions();
// 0.108.0 (the user, 2026-12-17): the program speaks English and German only. Removes the spelling dictionary add-ons of the
// other languages that versions 0.95 to 0.107 downloaded ("dictionary-fr" ...); returns the ids it removed.
QStringList pruneLanguageAddons();

// Windows 0.92.0: moves the folder of a newly unpacked version into its place. Windows refuses to move a folder
// while a file in it is still open: a program update was just started from it for its self-test and may not be
// quite gone, and a virus scanner may be reading the new files. So on Windows the move is tried again for up to
// five seconds (a release run failed on the single try, "Cannot create ...\data\core\<version>"); elsewhere it is
// one rename, as before. tries and waitMs are for the tests.
bool moveIntoPlace(const QString &from, const QString &to, int tries = 20, int waitMs = 250);

// ---- add-ons
struct Installed {
    Manifest manifest;
    QString dir;
    bool enabled = true;
    QStringList provides;
    // 0.80.0: an add-on with Linux libraries made for another runtime (the Qt 6.4 add-ons before 0.80.0): its
    // plugins are not loaded (they would bring a Qt Multimedia or a plugin of another Qt into this program)
    bool otherRuntime = false;
    // 0.100.0 (item 145): one of the program's own parts (builtinIds(), bundledIds()): it can be switched off, but not removed
    bool builtIn = false;
    // item 170: an add-on whose function is a part of the program now (replacedIds()): its plug-ins are not loaded; the
    // part that replaces it takes over its data. It stays installed (nothing deleted) and can be removed.
    bool replaced = false;
};
// item 170: add-ons whose function became a part of the program, and the part's id ("private-sticky-notes": "sticky-notes")
QHash<QString, QString> replacedIds();
// 0.80.0: does an add-on's native code fit this program? Linux add-ons with libraries name the runtime they
// were built for ("runtime" in manifest.json); one without it was made before 0.80.0 (Qt 6.4).
bool fitsRuntime(const Manifest &m);
QList<Installed> installedAddons();
// 0.92.0: false with the reason when the choice could not be written (it is then undone at the next start)
bool setEnabled(const QString &id, bool on, QString *error = nullptr);
bool removeAddon(const QString &id, QString *error);
QString addonsRoot();

// Folders named <kind> ("themes", "layouts", "scripts", "templates", "compile-formats",
// "plugins", "dictionaries") of all enabled add-ons.
QStringList contentDirs(const QString &kind);

// ---- program versions
struct CoreVersion {
    QString version;
    QString dir;           // empty for the built-in version
    bool builtIn = false;
    bool running = false;  // this process
    bool active = false;   // starts next time
    bool usable = true;    // false: built for another runtime
    QStringList whatsNew;
};
QList<CoreVersion> coreVersions();
bool setActiveCore(const QString &version, QString *error); // empty = built-in
bool removeCore(const QString &version, QString *error);
QString coreRoot();

// Message left by the start-up loader when it switched an update off
// (cleared by reading).
QString takeStartNotice();

// -1, 0, 1
int compareVersions(const QString &a, const QString &b);

} // namespace addons
} // namespace qb
