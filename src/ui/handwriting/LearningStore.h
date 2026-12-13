#pragma once
// 0.99.0 (handwriting, item 112): learning the writer's hand. Only corrected lines are kept: the picture of the ink and the
// corrected text, in files on this device (the program's data folder, "handwriting-lines"). They are never sent anywhere;
// the settings have an off switch and a delete. No learning itself happens in this part: a later part reads these files.
#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

namespace qb {
namespace handwriting {

class LearningStore
{
public:
    static QString folder();
    // Keeps one corrected line (a picture file and a text file with the same number). False when learning is off, when an
    // encrypted project is open (the files would be plain; 0.99.0), or when the files could not be written.
    static bool add(const QImage &picture, const QString &correctedText);
    static int count();
    // Drops the oldest lines until at most `keep` are left; returns how many were dropped.
    static int trim(int keep = kMaxLines);
    // 0.100.0 (AU-06): at most this many lines are kept; the oldest are dropped when a new one comes (a few thousand lines,
    // some hundred MB at most)
    static constexpr int kMaxLines = 3000;
    // Returns the number of lines deleted (the picture and the text both gone); `left`: the files that could not be deleted.
    // 0.105.0 (item 251): what was learned from them goes too (the writer's words and mix-ups, the trained layer).
    static int removeAll(QStringList *left = nullptr);
    // 0.105.0 (item 251): every kept line, oldest first (the picture's file and the corrected text)
    struct Line {
        QString picture, text;
    };
    static QList<Line> all();
};

} // namespace handwriting
} // namespace qb
