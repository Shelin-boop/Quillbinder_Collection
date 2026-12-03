#pragma once
// 0.100.0 (item 140): the one speech model of the program's catalog (id "whisper-large-v3-turbo-q8") put on the disk without a download, for
// the suites that need Speech Transcription to have a model: the file has the catalog's size (a sparse file: it takes no room) and the
// description of a whisper.cpp model at its start (Large v3 Turbo: 32 and 4 layers, 128 mel bands, 51866 words), and the
// marker ".checked" that says the program checked it. The fake AI engine and QB_SPEECH_FAKE load it; the real engine would not.
// A "marker" text is written after the 48 bytes of the description (the fake engine reads it: "FAIL", "CRASH", "EMPTY").
#include "core/AiCatalog.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QString>
#include <QtEndian>

namespace speechtest {

inline QByteArray turboHeader()
{
    QByteArray h(48, '\0');
    auto put = [&h](int index, qint32 v) { qToLittleEndian(v, h.data() + 4 * index); };
    put(0, 0x67676d6c);   // "ggml"
    const qint32 v[11] = {51866, 1500, 1280, 20, 32, 448, 1280, 20, 4, 128, 7};
    for (int i = 0; i < 11; ++i)
        put(1 + i, v[i]);
    return h;
}

inline QString catalogModelId() { return QStringLiteral("whisper-large-v3-turbo-q8"); }

// returns the model's file
inline QString installCatalogModel(const QByteArray &marker = QByteArray())
{
    const qb::ai::CatalogModel *m = qb::ai::Catalog::builtIn().model(catalogModelId());
    const QString dir = qb::ai::modelDir(catalogModelId());
    QDir().mkpath(dir);
    const QString file = dir + QLatin1Char('/') + (m ? m->model : QStringLiteral("ggml-large-v3-turbo-q8_0.bin"));
    QFile f(file);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(turboHeader() + marker);
        f.resize(m ? m->files.first().size : 874188075);
        f.close();
    }
    QFile ok(dir + QStringLiteral("/.checked"));
    if (ok.open(QIODevice::WriteOnly))
        ok.write("ok\n");
    return file;
}

inline void removeCatalogModel() { QDir(qb::ai::modelDir(catalogModelId())).removeRecursively(); }

} // namespace speechtest
