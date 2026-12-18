#include "ui/handwriting/LearningStore.h"
#include "core/crypto/Vault.h"

#include "ui/handwriting/HandwritingSettings.h"
#include "ui/handwriting/HandLearning.h"
#include "ui/handwriting/OnnxRecognizer.h"

#ifdef Q_OS_WIN
#include "ui/ToolHost.h"
#endif
#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSettings>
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
    // 0.109.0 (the audit of 2026-12-18, item 384): the writer's ink and words are readable by their owner only, as the keys and
    // the wallet are (not the system's default rights, which let other accounts read them where the home folder is open)
    return f.open(QIODevice::WriteOnly) && f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
           && f.write(data) == data.size() && f.commit();
}

bool LearningStore::add(const QImage &picture, const QString &correctedText)
{
    if (!HandwritingConfig::instance().get().learning || picture.isNull() || correctedText.trimmed().isEmpty())
        return false;
    // 0.99.0 (encryption review H2): the files are plain (the picture of the ink and the corrected text are the writer's
    // words): while an encrypted project is open, nothing is kept
    if (vault::active())
        return false;
    if (!QDir().mkpath(folder()))
        return false;
#ifdef Q_OS_WIN
    // Require a private, inheritable DACL before creating either temporary file.
    if (!toolhost::Host::linkDirSafe(folder(), true))
        return false;
#else
    // (384) the folder too, so that lines kept by an older version are closed to other accounts as well
    QFile::setPermissions(folder(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
#endif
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
    // 0.105.0 (item 251): what was learned from the lines
    WriterHand::instance().clear();
    if (auto *onnx = qobject_cast<OnnxRecognizer *>(Recognizer::current()))
        onnx->forgetPersonal();
    QSettings().remove(QStringLiteral("handwriting/layerTriedAt"));
    if (QFile::exists(PersonalLayer::file()) && !QFile::remove(PersonalLayer::file()) && left)
        *left << QDir::toNativeSeparators(PersonalLayer::file());
    if (QFile::exists(WriterHand::file()) && left)
        *left << QDir::toNativeSeparators(WriterHand::file());
    return n;
}

QList<LearningStore::Line> LearningStore::all()
{
    QList<Line> out;
    QDir d(folder());
    for (const QString &base : lines(d)) {
        QFile t(d.filePath(base + QStringLiteral(".txt")));
        const QString picture = d.filePath(base + QStringLiteral(".png"));
        if (!QFile::exists(picture) || !t.open(QIODevice::ReadOnly))
            continue;
        out << Line{picture, QString::fromUtf8(t.readAll())};
    }
    return out;
}

} // namespace handwriting
} // namespace qb
