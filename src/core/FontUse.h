#pragma once
// Which fonts a project's files name (0.111.0): for the fonts that travel with a shared project (ui/ProjectFonts.h) and for the list
// "Fonts of This Project". Read from the files, not from the open texts: a document that nobody opened counts too, and nothing of the
// editor is touched. No window is needed.
//
// What names a font: the project file (the project's font, the styles, the script format, the font for compiling), the spans of
// Markdown texts and notes, the runs of RTF texts and notes (a font that is only listed in the font table is not used), the
// default font of a mind map, the project's look (settings/look.json), and the data of objects and writing tools.
#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

namespace qb {
namespace fontuse {

// The families one file names, as written there, each once. `relativePath`: relative to the project's folder (its kind and ending
// say how the file is read). A file of no kind that names fonts gives nothing.
QStringList familiesIn(const QString &relativePath, const QByteArray &data);

// The files of a project folder that can name a font, relative, in a stable order (snapshots, media and settings of one device
// are not among them)
QStringList filesToRead(const QString &projectFolder);

// Reads a project's files piece by piece: next() reads one file, so that the caller says when and how much. A file that is as it was
// (size and time) is not read again. Used from one thread at a time.
class Scan
{
public:
    explicit Scan(const QString &projectFolder) : m_folder(projectFolder) {}
    void start();        // lists the files anew
    bool next();         // reads one file; false: all are read
    // family (as written first) -> how many files name it
    QHash<QString, int> result() const;
    int filesRead() const { return m_read; } // since the Scan was made (tests)
    QString folder() const { return m_folder; }

private:
    struct Known {
        qint64 size = -1, time = 0;
        QStringList families;
    };
    QString m_folder;
    QStringList m_files;
    int m_at = 0;
    int m_read = 0;
    QHash<QString, Known> m_known;
};

} // namespace fontuse
} // namespace qb
