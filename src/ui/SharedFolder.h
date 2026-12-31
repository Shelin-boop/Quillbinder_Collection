// 0.114.0: where the folder of a shared project lies.
//   - The folder was moved or copied by hand: the program's list of shared projects has it at another place, or not at all. Such a folder opened as any project,
//     without a word, and nothing that was written there reached the other devices. The writer is asked now.
//   - Another program (OneDrive, Dropbox ...) changed files in the folder: core/collab/KnownFiles.h keeps the newest text, and the writer is told what happened.
//     The place itself is no reason to ask or to warn (0.115.0): a shared project may lie in the folder of a sync program, and everything works there.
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

// What another program did in the folder of a shared project just now (`what`; "" = nothing): told in a window beside the writing, until the writer does not want
// to see it any more.
void tellFolderTouched(QWidget *parent, const QString &folder, const QString &uuid, const QString &what);

} // namespace livesync
} // namespace qb
