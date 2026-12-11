#pragma once
// 0.104.0 (item 235): Help > Uninstall Quillbinder... (Linux and Windows; not on Android, where the system removes an app with
// its data). This part says which files and folders go and removes them; the window (ui/UninstallDialog.*) asks, offers to save
// the encryption keys first, ends Live Sync, takes the secrets out of the key store and the entry out of the application menu.
//
// What goes: the program's settings file, its data folder (settings layers, profiles, own themes, layouts, templates, scripts,
// add-ons and built-in parts, AI models and engines, dictionaries, handwriting data, Live Sync's data, the key ring, the wallet,
// crash reports, sessions, the update state), its folders of local data and caches, and on Linux the AppImage itself, last
// (with the copy an update left beside it). What stays: every project (also the working copies of Scrivener projects and the
// welcome project), the backups, the emergency copies of texts, the fonts added with Format > Font (other programs may use them),
// and what the system keeps of its own (the desktop's list of recent files, the journal, crash dumps).
//
// Windows (its own phase): the program folder itself is not removed here (a running program cannot remove its own folder).
#include <QString>
#include <QStringList>

namespace qb {
namespace uninstall {

struct Plan {
    QStringList remove;   // files and folders that go, in this order (the program file last)
    QStringList keep;     // folders inside the program's own folders that stay (backups, emergency copies, projects)
    QString program;      // the program file (the AppImage); empty when none is known (a build, a test, Windows)
};

// The places that stay even when they are inside a folder that goes: `keepInside` (the caller's: the backup folder, the welcome
// project, open projects) and the data folder's own Backups, Emergency and ScrivenerProjects.
Plan plan(const QStringList &keepInside);

// Removes what `plan` names; `failed` gets the paths that could not be removed. A folder that stays is never entered.
bool run(const Plan &plan, QStringList *failed);

} // namespace uninstall
} // namespace qb
