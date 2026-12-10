#include "ui/handwriting/LearningStore.h"
#include "core/crypto/Vault.h"

#include "ui/handwriting/HandwritingSettings.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

namespace qb {
namespace handwriting {

QString LearningStore::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/handwriting-lines");
}

static bool writeChecked(const QString &path, const QByteArray &data)
{
    QSaveFile f(path); // (nothing is put in place unless every byte was written)
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

bool LearningStore::add(const QImage &picture, const QString &correctedText)
{
    if (!HandwritingConfig::instance().get().learning || picture.isNull() || correctedText.trimmed().isEmpty())
        return false;
    // 0.99.0 (encryption review H2): the files are plain (the picture of the ink and the corrected text are the writer's
    // words): while an encrypted project is open, nothing is kept
    if (vault::active())
        return false;
    QDir().mkpath(folder());
    const QString base = QStringLiteral("%1/%2-%3").arg(folder(), QString::number(QDateTime::currentMSecsSinceEpoch()),
                                                        QString::number(count()));
    // item 189: the picture and its text are kept together or not at all, and every write is checked
    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !picture.save(&buffer, "PNG"))
        return false;
    if (!writeChecked(base + QStringLiteral(".txt"), correctedText.toUtf8()))
        return false;
    if (!writeChecked(base + QStringLiteral(".png"), png)) {
        QFile::remove(base + QStringLiteral(".txt"));
        return false;
    }
    trim(kMaxLines);
    return true;
}

// the picture and the text of one line: true when both are gone (a line half removed counts as still there, and the
// next trim or removal takes the rest)
static bool removeLine(const QDir &d, const QString &base, QStringList *left)
{
    bool gone = true;
    for (const QString &name : {base + QStringLiteral(".txt"), base + QStringLiteral(".png")}) {
        const QString path = d.filePath(name);
        if (!QFile::exists(path) || QFile::remove(path))
            continue;
        gone = false;
        if (left)
            *left << QDir::toNativeSeparators(path);
    }
    return gone;
}

// every line of the folder by its name without the ending, oldest first (the names start with the time in milliseconds,
// 13 digits: the name order is the age order)
static QStringList lines(const QDir &d)
{
    QStringList out;
    for (const QString &f : d.entryList({QStringLiteral("*.png"), QStringLiteral("*.txt")}, QDir::Files, QDir::Name))
        if (const QString base = f.chopped(4); out.isEmpty() || out.last() != base)
            out << base;
    return out;
}

int LearningStore::trim(int keep)
{
    QDir d(folder());
    const QStringList all = lines(d);
    int dropped = 0;
    for (int i = 0; i < int(all.size()) - qMax(0, keep); ++i)
        if (removeLine(d, all.at(i), nullptr))
            ++dropped;
    return dropped;
}

int LearningStore::count()
{
    return int(lines(QDir(folder())).size());
}

int LearningStore::removeAll(QStringList *left)
{
    QDir d(folder());
    int n = 0;
    for (const QString &base : lines(d))
        if (removeLine(d, base, left))
            ++n;
    return n;
}

} // namespace handwriting
} // namespace qb
