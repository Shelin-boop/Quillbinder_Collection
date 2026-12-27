#pragma once
// Font files of a project (0.111.0): fonts/<first 32 hex digits of the file's SHA-256>.<ttf|otf|ttc|otc>.
//
// A shared project takes the fonts that its texts use along, so that a device without them shows the same text. A font file is
// named by its content: two devices that add the same font write the same file, and a file that was changed on the way no longer
// fits its name. It comes from another device, so it counts as input nobody has checked: inspect() reads only the frame of the
// file (the table directory, "name", "OS/2") with every offset checked, needs no window and no font library, and is what the host
// asks before it takes a font into the project (also one that runs without a screen: it stores the files and never opens them).
// Only a file that passed check() is handed to Qt (text/ProjectFontFiles.h), which lets FreeType read it.
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace qb {
namespace fontfile {

constexpr qint64 kMaxBytes = qint64(64) * 1024 * 1024; // one file (the largest collections for Chinese, Japanese and Korean stay below)
constexpr int kMaxFaces = 64;                          // of one collection

inline QString folderName() { return QStringLiteral("fonts"); }

// "<32 lower-case hex digits>.<ttf|otf|ttc|otc>"; *hash gets the digits
bool isFontName(const QString &fileName, QString *hash = nullptr);

struct Face {
    QStringList families;   // the names a text can give the font by: the family, the typographic family, in every language of the file
    QString style;          // "Bold Italic" ...
    bool restricted = false; // OS/2 fsType bit 1: "Restricted License embedding", the font may not be passed on
};
struct Info {
    bool ok = false;
    QString error;    // a short reason in English, for a log or a test
    QString suffix;   // by the content: ttf, otf, ttc, otc
    QList<Face> faces;
    bool restricted() const; // one of its faces is
    bool provides(const QString &family) const;
    QStringList families() const;
};
// Whether the bytes are a font of outlines with a sane frame. Bitmap fonts, Type 1 fonts, web fonts (WOFF) are not.
Info inspect(const QByteArray &bytes);

// the name the file has in a project ("" when it is no font that can go into one)
QString nameFor(const QByteArray &bytes, Info *info = nullptr);
// The receiver's check: the name is a font's name and fits the content, the size is within the limit, the content is a font
bool check(const QString &fileName, const QByteArray &bytes, QString *why = nullptr, Info *info = nullptr);

} // namespace fontfile
} // namespace qb
