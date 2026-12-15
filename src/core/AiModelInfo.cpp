#include "core/AiModelInfo.h"
#include "core/PathSafety.h"

#include "core/Paths.h"
#include "core/SystemMemory.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLocale>

namespace qb {
namespace ai {

namespace {
RemovedFilesProvider &provider()
{
    static RemovedFilesProvider p;
    return p;
}

// folders of <data>/ai-models that the program keeps itself and that no catalog id names (Read Aloud's unpacked voice and
// style packs, and the folders a pack is unpacked into): never a leftover of a removed model
bool programOwnedFolder(const QString &name)
{
    return name == QLatin1String("read-aloud-voices") || name == QLatin1String("read-aloud-styles") || name.endsWith(QLatin1String(".new"));
}

QString gigabytes(qint64 bytes) { return QLocale().toString(double(bytes) / (1024.0 * 1024 * 1024), 'f', 1); }
} // namespace

Fit fitsThisComputer(const CatalogModel &m)
{
    Fit f;
    const qint64 need = qint64(m.memoryMB) * 1024 * 1024;
    if (need <= 0) {
        f.kind = Fit::Fits;
        f.text = QCoreApplication::translate("qb::ai", "Needs no memory of its own");
        return f;
    }
    const sysmem::Figures ram = sysmem::ram();
    if (!ram.valid()) {
        f.text = QCoreApplication::translate("qb::ai", "Not known: this computer's memory cannot be read");
        return f;
    }
    if (double(need) > 0.8 * double(ram.total)) {
        QString card;
        if (fitsOnACard(need, &card)) {   // the memory of a graphics card is the one the model goes into
            f.kind = Fit::Fits;
            f.text = QCoreApplication::translate("qb::ai", "Fits on the graphics card %1").arg(card);
            return f;
        }
        f.kind = Fit::TooLarge;
        f.text = QCoreApplication::translate("qb::ai", "Does not fit: needs %1 GB; Quillbinder uses at most 80 % of the %2 GB of this computer (%3 GB)")
                     .arg(gigabytes(need), gigabytes(ram.total), gigabytes(qint64(0.8 * double(ram.total))));
        return f;
    }
    if (double(ram.total - ram.available + need) > 0.8 * double(ram.total)) {
        f.kind = Fit::FitsAfterUnload;
        f.text = QCoreApplication::translate("qb::ai", "Fits, but other models or programs must give room first (%1 % of the memory is in use)")
                     .arg(int(100.0 * ram.usedShare() + 0.5));
        return f;
    }
    f.kind = Fit::Fits;
    f.text = QCoreApplication::translate("qb::ai", "Fits this computer");
    return f;
}

qint64 folderSize(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.exists())
        return 0;
    if (!fi.isDir())
        return fi.size();
    qint64 n = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        n += it.fileInfo().size();
    }
    return n;
}

qint64 sizeOnDisk(const CatalogModel &m) { return folderSize(modelDir(m.id)); }

void setRemovedFilesProvider(RemovedFilesProvider p) { provider() = std::move(p); }

QString legacySpeechModelsDir() { return dataDir() + QStringLiteral("/tools/speech-transcription/models"); }

QList<RemovedFile> removedModelFiles()
{
    QList<RemovedFile> out;
    if (provider()) {
        out = provider()();
    } else {
        const Catalog &cat = Catalog::builtIn();
        const QDir root(modelsRoot());
        for (const QFileInfo &fi : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name)) {
            if (cat.model(fi.fileName()) || programOwnedFolder(fi.fileName()) || pathsafety::isLink(fi))
                continue;
            RemovedFile r;
            r.path = fi.absoluteFilePath();
            r.label = fi.fileName();
            r.size = folderSize(r.path);
            out << r;
        }
    }
    const QDir old(legacySpeechModelsDir());
    for (const QFileInfo &fi : old.entryInfoList(QDir::Files | QDir::Hidden, QDir::Name)) {
        if (pathsafety::isLink(fi))
            continue;
        RemovedFile r;
        r.path = fi.absoluteFilePath();
        r.label = fi.fileName();
        r.size = fi.size();
        out << r;
    }
    return out;
}

bool removeRemovedFile(const QString &path, QString *error)
{
    bool listed = false;
    for (const RemovedFile &r : removedModelFiles())
        listed = listed || QDir::cleanPath(r.path) == QDir::cleanPath(path);
    auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (!listed)
        return fail(QCoreApplication::translate("qb::ai", "%1 is not a file of a removed model.").arg(QDir::toNativeSeparators(path)));
    const bool ok = removePathNoFollow(path);
    if (!ok)
        return fail(QCoreApplication::translate("qb::ai", "%1 could not be removed completely.").arg(QDir::toNativeSeparators(path)));
    return true;
}

} // namespace ai
} // namespace qb
