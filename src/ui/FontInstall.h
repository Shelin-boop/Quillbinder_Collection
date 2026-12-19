#pragma once
// Format > Font (0.17): adding fonts without leaving the program.
//
// Fonts are copied into the app's own font folder (userFontDir(): "fonts" in Qt's GenericDataLocation, the app's
// folder on a tablet). The program registers the new files with Qt at once, so the font lists show them without a
// restart; other apps do not see them. (Android 0.109.0, item 369 stage 3b: the desktop's font manager of the Linux
// program is the Linux line's.)

#include <QString>
#include <QStringList>

namespace qb {
namespace fontinstall {

// ~/.local/share/fonts (made when missing).
QString userFontDir();
// The suffixes of font files the program installs (ttf, otf, ...).
QStringList fontSuffixes();
bool isFontFile(const QString &path);

struct Result {
    QStringList installed;   // file names copied
    QStringList families;    // font families that came with them
    QStringList skipped;     // "name: reason"
};

// Copies font files (and the font files inside .zip archives) into the user's
// font folder and registers them with Qt. A file of the same name and content
// is not copied again; one of the same name and other content gets a number.
Result install(const QStringList &files, const QString &targetDir = QString());

// Registers the font files of the user's font folders (~/.local/share/fonts,
// ~/.fonts) that this process does not know yet: fonts installed by another
// program while this one runs. Returns the families that are new.
QStringList reload();

// Refreshes fontconfig's cache for the folder (fc-cache, in the background).
void refreshCache(const QString &dir);

} // namespace fontinstall
} // namespace qb
