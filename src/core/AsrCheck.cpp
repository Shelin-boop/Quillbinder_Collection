#include "core/AsrCheck.h"
#include "core/PathSafety.h"

#include "core/AiEngine.h"
#include "core/WavRead.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QFile>
#include <QVector>
#include <QtEndian>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/resource.h>

namespace qb {
namespace ai {

bool readWav16k(const QString &file, QVector<float> *out, QString *error)
{
    // TRANSCRIPTION-6: the checked reader shared with the add-on Speech Transcription
    return wav::readMono16k(file, out, error);
}

AsrCheckResult checkAsrModel(const QString &modelFile, const QString &wavFile)
{
    AsrCheckResult r;
    if (!QFile::exists(modelFile)) {
        r.error = QCoreApplication::translate("qb::ai", "The model file is not there.");
        return r;
    }
    QVector<float> pcm;
    if (!readWav16k(wavFile, &pcm, &r.error))
        return r;
    r.audioSeconds = pcm.size() / 16000.0;
    QString why;
    if (!Engine::instance().ensureLoaded(&why)) {
        r.error = why;
        return r;
    }
    Model model(QStringLiteral("asr-check"));
    ModelFiles files;
    files.kind = QBAI_ASR_WHISPER;
    files.model = modelFile;
    files.name = QCoreApplication::translate("qb::ai", "the model to check");
    if (!model.load(files, QStringLiteral("cpu"), &r.error))
        return r;
    QElapsedTimer t;
    t.start();
    QString text;
    const bool ok = model.transcribe(pcm, QStringLiteral("en"), false, {}, nullptr, &text, &r.error);
    r.seconds = t.elapsed() / 1000.0;
    model.unload();
    if (!ok)
        return r;
    r.text = text.simplified();
    // a model that writes nothing, or only marks, is not usable: the clip holds a sentence
    if (r.text.split(QLatin1Char(' '), Qt::SkipEmptyParts).size() < 3) {
        r.error = QCoreApplication::translate("qb::ai", "The model wrote no text for the test recording.");
        return r;
    }
    r.ok = true;
    return r;
}

int runCheckAsrModelCommand(const QString &modelFile, const QString &wavFile)
{
    const AsrCheckResult r = checkAsrModel(modelFile, wavFile);
    if (r.ok) {
        std::printf("OK %s\n", qPrintable(r.text.left(400)));
        std::fflush(stdout);
        return 0;
    }
    std::printf("ERROR %s\n", qPrintable(r.error.simplified().left(400)));
    std::fflush(stdout);
    return 1;
}

} // namespace ai
} // namespace qb
