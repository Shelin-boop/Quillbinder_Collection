#pragma once
// The files behind the families of Windows' own list of fonts (Windows 0.111.0, for the fonts of a shared project).
//
// Qt lists the fonts of Windows through DirectWrite and keeps no file names, so DirectWrite is asked again: the same list
// (the system's fonts, grouped by the family their makers named), and the file of each face.
#include <QString>
#include <QStringList>

namespace qb {
namespace winfonts {

// The files of the font that `family` belongs to, each once. A design that Windows lists as a family of its own ("Sitka Text",
// "Segoe UI Light") gives the files of the whole font ("Sitka", "Segoe UI"), as separate() does on Linux. Empty: no such
// family, or its files are not on this computer.
QStringList filesOf(const QString &family);

} // namespace winfonts
} // namespace qb
