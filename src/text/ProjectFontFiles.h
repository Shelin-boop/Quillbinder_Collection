#pragma once
// The fonts a project brings along (0.111.0): the files of its folder fonts/ (core/FontFile.h), made known to this program only.
//
// They are never installed in the system. Every file is checked (its name is its checksum, the frame of the file is sane) and given
// to Qt as the bytes that were checked, so that nothing between the check and the use can change them; Qt lets FreeType read them.
// A font the system has itself wins: a file whose families are installed here is left alone. What was made known stays so until
// the program ends (Qt reads all its fonts anew when one is taken away); in the system nothing is left behind.
#include "core/FontFile.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace qb {
namespace projectfonts {

// one file of a project's fonts/
struct Stored {
    QString file;            // "<hash>.ttf"
    QString path;
    qint64 size = 0;
    fontfile::Info info;     // info.ok false: damaged, or not readable now (info.error)
};
// The font files of a project's folder, by name. Each is read once per program run while its size and time stay.
QList<Stored> stored(const QString &projectFolder);
// the same for one file, or an entry with info.ok false
Stored look(const QString &path);

enum class Added { Already, SystemHas, Registered, Refused };
// Makes the font known to this program (the main thread; the program needs a window system)
Added add(const QString &path, QString *why = nullptr);
// add() for every font file of the project, for at most `budgetMs` (before a project's texts are laid out the first time). The files
// that are left, for later; *arrived gets the families that are new.
QStringList addAll(const QString &projectFolder, int budgetMs, QStringList *arrived = nullptr);
// Whether the family is here only because a project brought it
bool cameWithProject(const QString &family);

// The families as a font file names them, and the ones text/FontFaces.h made of their designs
QStringList familiesNow(const QStringList &families);

} // namespace projectfonts
} // namespace qb
