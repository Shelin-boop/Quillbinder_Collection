// 0.114.0: where the folder of a shared project lies.
//   - The folder was moved or copied by hand: the program's list of shared projects has it at another place, or not at all. Such a folder opened as any project,
//     without a word, and nothing that was written there reached the other devices. The writer is asked now.
//   - The folder lies in the one of a sync program (OneDrive, Dropbox ...), or such a program changed files in it: both keep the same files in step, and an older
//     file can come back at any time (core/collab/KnownFiles.h keeps the newest text then). The writer is told, and how to get the project out of there.
#pragma once

#include "core/collab/Registry.h"

#include <QString>

class QWidget;

namespace qb {
namespace livesync {

enum class Elsewhere {
    No,     // the folder is where the list has it, or nothing of Live Sync is in it
    Moved,  // the list has the project in a folder where there is no project any more
    Copy,   // the project is in the folder that the list names; this is a copy of it
    Unknown // a copy of another device's project that this device does not share (it was set up anew, or the folder comes from another computer)
};
// `dir`: the folder of the program's list (registry.json). The folder's key is unlocked, or it is not encrypted.
Elsewhere elsewhere(const QString &dir, const QString &folder, collab::RegistryEntry *entry = nullptr);

enum class OpenAs { Here, Shared, OtherFolder, Cancel };
// Asks when the folder is not where it should be. Here: opened as it is; Shared: the list names this folder now; OtherFolder: `*other` is to be opened.
OpenAs askElsewhere(QWidget *parent, const QString &dir, const QString &folder, QString *other);

// The project lies in the folder of a sync program: before it is shared. False: the writer does not want to share it there.
bool syncedFolderFlow(QWidget *parent, const QString &folder);
// ... of a project that is shared: told in a window beside the writing, until the writer does not want to see it any more. `what`: what such a program did in the
// folder just now ("" = nothing; then the place itself is the reason, if it is one).
void tellSyncedFolder(QWidget *parent, const QString &folder, const QString &title, const QString &uuid, const QString &what = QString());

} // namespace livesync
} // namespace qb
