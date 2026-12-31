#pragma once
// Windows 0.115.0: the program's folder was moved (another folder, a USB stick with another drive letter). Its data folder holds the copies of joined projects,
// and several files in it name them by their whole path: livesync/registry.json, the recent projects in the settings, keyring/projects, cleanups.json. Before
// 0.115 they went on naming the old place, so the joined projects were gone from the program, though their files had come along.
//
// The files keep their form, so that an earlier version reads them as ever. Instead, the data folder has a note of where it lies (place.json); when a start
// finds another place there, the paths follow:
//   - below the old data folder: always;
//   - below the old program folder, or, when only the drive letter is another one, on that drive: when nothing is at the old place and something at the new one.
// All other paths stay. A data folder that is only a copy (the old one is still there, with the same number in its note) keeps the old paths: both programs are
// one device for Live Sync, and two copies of a joined project under one name would write over each other.
#include <QString>
#include <QStringList>

namespace qb {
namespace portable {

struct FolderMove {
    QString from;       // the data folder's earlier place ("": it was not moved)
    QStringList files;  // the files in which paths followed
    QStringList failed; // ... and those that could not be written: the next start tries again
    bool copy = false;  // the old data folder is still there: nothing was changed
};
// Before anything of the data folder is read (main(), before the service of Live Sync and before the settings). A start at the known place reads one small file.
FolderMove followMovedData(const QString &data);

// One path or text with paths in it, as it is after the move from data folder `from` to `to`
QString followedPath(const QString &text, const QString &from, const QString &to);

} // namespace portable
} // namespace qb
