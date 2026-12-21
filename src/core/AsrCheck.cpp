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

QString asrCheckFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/asr-check");
}

bool writeAsrCheckRequest(const QString &modelFile, const QString &wavFile, QString *error)
{
    const QString dir = asrCheckFolder();
    qb::pathsafety::removeTree(dir);   // (the files of an earlier check)
    if (!QDir().mkpath(dir)) {
        if (error)
            *error = QCoreApplication::translate("qb::ai", "The folder for the test transcription cannot be made.");
        return false;
    }
    QSaveFile f(dir + QStringLiteral("/request.json"));
    const QByteArray bytes = QJsonDocument(QJsonObject{{QStringLiteral("model"), modelFile}, {QStringLiteral("wav"), wavFile}}).toJson();
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        if (error)
            *error = QCoreApplication::translate("qb::ai", "The request for the test transcription cannot be written.");
        return false;
    }
    return true;
}

QString asrCheckServiceWork(const QString &dir, int *code)
{
    {
        QFile pid(dir + QStringLiteral("/pid"));
        if (pid.open(QIODevice::WriteOnly))
            pid.write(QByteArray::number(QCoreApplication::applicationPid()));
    }
    QFile req(dir + QStringLiteral("/request.json"));
    QString line;
    int c = 1;
    if (!req.open(QIODevice::ReadOnly)) {
        line = QStringLiteral("ERROR ") + QCoreApplication::translate("qb::ai", "The request for the test transcription is not there.");
    } else {
        const QJsonObject o = QJsonDocument::fromJson(req.readAll()).object();
        req.close();
#ifdef QB_TEST_SWITCHES
        // (test builds, Android 0.109.0) the test switches of the suite that asked (TranscriptionModel.cpp: the service's process has
        // the app's own environment)
        const QJsonObject testEnv = o.value(QStringLiteral("testEnv")).toObject();
        for (auto it = testEnv.begin(); it != testEnv.end(); ++it)
            if (it.key().startsWith(QLatin1String("QB_")))
                qputenv(it.key().toLatin1().constData(), it.value().toString().toUtf8());
#endif
        QFile::remove(req.fileName());   // (one check per request: a service started again finds none)
        const AsrCheckResult r = checkAsrModel(o.value(QStringLiteral("model")).toString(), o.value(QStringLiteral("wav")).toString());
        line = r.ok ? QStringLiteral("OK ") + r.text.left(400) : QStringLiteral("ERROR ") + r.error.simplified().left(400);
        c = r.ok ? 0 : 1;
    }
    QSaveFile out(dir + QStringLiteral("/result.json"));
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(QJsonObject{{QStringLiteral("line"), line}}).toJson());
        out.commit();
    }
    if (code)
        *code = c;
    return line;
}

int runAsrCheckService()
{
    // low priority, and the first to be stopped when memory runs out, as the check's process on Linux
    ::setpriority(PRIO_PROCESS, 0, 19);
    {
        QFile adj(QStringLiteral("/proc/self/oom_score_adj"));
        if (adj.open(QIODevice::WriteOnly))
            adj.write("1000");
    }
    int code = 1;
    asrCheckServiceWork(asrCheckFolder(), &code);
    std::fflush(nullptr);
    // the process ends here: Qt calls main() once per process, and the next check starts the service in a new one
    std::_Exit(code);
}

} // namespace ai
} // namespace qb
