#include "core/AsrCheck.h"

#include "core/AiEngine.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QVector>
#include <QtEndian>
#include <cstdio>
#include <cstring>

namespace qb {
namespace ai {

bool readWav16k(const QString &file, QVector<float> *out, QString *error)
{
    auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return fail(QCoreApplication::translate("qb::ai", "The recording %1 cannot be read.").arg(file));
    const QByteArray d = f.readAll();
    if (d.size() < 44 || !d.startsWith("RIFF") || d.mid(8, 4) != "WAVE")
        return fail(QCoreApplication::translate("qb::ai", "%1 is no WAV file.").arg(file));
    int pos = 12, fmt = 0, channels = 0, rate = 0, bits = 0;
    QByteArray data;
    while (pos + 8 <= d.size()) {
        const QByteArray id = d.mid(pos, 4);
        const qint64 len = qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(d.constData()) + pos + 4);
        const auto *p = reinterpret_cast<const uchar *>(d.constData()) + pos + 8;
        if (id == "fmt " && pos + 8 + 16 <= d.size()) {
            fmt = qFromLittleEndian<quint16>(p);
            channels = qFromLittleEndian<quint16>(p + 2);
            rate = int(qFromLittleEndian<quint32>(p + 4));
            bits = qFromLittleEndian<quint16>(p + 14);
        } else if (id == "data") {
            data = d.mid(pos + 8, int(qMin<qint64>(len, d.size() - pos - 8)));
        }
        pos += int(8 + len + (len & 1));
    }
    const int bytes = bits / 8;
    if (channels <= 0 || rate <= 0 || data.isEmpty() || (fmt != 1 && fmt != 3) || bytes < 1 || bytes > 4)
        return fail(QCoreApplication::translate("qb::ai", "%1 has a WAV format that is not read here.").arg(file));
    const int frames = int(data.size()) / (bytes * channels);
    QVector<float> mono(frames);
    const auto *p = reinterpret_cast<const uchar *>(data.constData());
    for (int i = 0; i < frames; ++i) {
        float sum = 0;
        for (int c = 0; c < channels; ++c, p += bytes) {
            float v = 0;
            if (fmt == 3 && bytes == 4) {
                const quint32 u = qFromLittleEndian<quint32>(p);
                memcpy(&v, &u, 4);
            } else if (bytes == 1) {
                v = (int(p[0]) - 128) / 128.0f;
            } else if (bytes == 2) {
                v = qFromLittleEndian<qint16>(p) / 32768.0f;
            } else if (bytes == 3) {
                qint32 x = (p[0] << 8) | (p[1] << 16) | (qint32(p[2]) << 24);
                v = (x >> 8) / 8388608.0f;
            } else {
                v = qFromLittleEndian<qint32>(p) / 2147483648.0f;
            }
            sum += v;
        }
        mono[i] = sum / channels;
    }
    if (rate == 16000) {
        *out = mono;
        return true;
    }
    const int n = int(qint64(frames) * 16000 / rate);
    out->resize(n);
    for (int i = 0; i < n; ++i) {   // linear interpolation: enough for a test clip
        const double at = double(i) * rate / 16000.0;
        const int a = int(at);
        const float frac = float(at - a);
        const float x0 = mono[qMin(a, frames - 1)], x1 = mono[qMin(a + 1, frames - 1)];
        (*out)[i] = x0 + (x1 - x0) * frac;
    }
    return true;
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
