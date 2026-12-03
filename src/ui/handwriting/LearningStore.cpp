#include "ui/handwriting/LearningStore.h"
#include "core/crypto/Vault.h"

#include "ui/handwriting/HandwritingSettings.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace qb {
namespace handwriting {

QString LearningStore::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/handwriting-lines");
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
    if (!picture.save(base + QStringLiteral(".png"), "PNG"))
        return false;
    QFile f(base + QStringLiteral(".txt"));
    if (!f.open(QIODevice::WriteOnly)) {
        QFile::remove(base + QStringLiteral(".png"));
        return false;
    }
    f.write(correctedText.toUtf8());
    f.close();
    trim(kMaxLines);
    return true;
}

int LearningStore::trim(int keep)
{
    QDir d(folder());
    // the names start with the time in milliseconds (13 digits): the name order is the age order
    QStringList pngs = d.entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    int dropped = 0;
    for (int i = 0; i < int(pngs.size()) - qMax(0, keep); ++i) {
        const QString base = pngs.at(i).chopped(4);
        if (d.remove(pngs.at(i)))
            ++dropped;
        d.remove(base + QStringLiteral(".txt"));
    }
    return dropped;
}

int LearningStore::count()
{
    return int(QDir(folder()).entryList({QStringLiteral("*.png")}, QDir::Files).size());
}

int LearningStore::removeAll()
{
    QDir d(folder());
    int n = 0;
    for (const QString &f : d.entryList({QStringLiteral("*.png"), QStringLiteral("*.txt")}, QDir::Files))
        if (d.remove(f) && f.endsWith(QLatin1String(".png")))
            ++n;
    return n;
}

} // namespace handwriting
} // namespace qb
