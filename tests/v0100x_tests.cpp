// 0.100.0, the findings that were fixed only in part, finished (no display needed; seconds):
//   - TRANSCRIPTION-6: the checked WAV reader stops when asked (the worker thread's Cancel), without a message
//   - TRANSCRIPTION-13: the process that checks a model of one's own runs with limits (address space, processor time) that follow
//     the model's size and the time allowed
//   - 1.0 (item 161): on Android the check runs in the program's service of a process of its own; the service's work (the request
//     read, the result written) and how the add-on reads where the service stands (result, process gone, never started)
// The other parts have their checks where their neighbors are: Cancel and the file read in the engine's worker (v0100g), the vault's
// streaming seal and the save batch (v0990f), the hashing of kept downloads (v0100f), the key store's calls without waiting (v0100d).
// (./qb_v0100x_tests; exit code = number of failed checks)
#include "core/AsrCheck.h"
#include "core/WavRead.h"
#include "transcription-model/TranscriptionModel.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLocale>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QtEndian>
#include <atomic>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}

static bool writeWav(const QString &path, int seconds)
{
    const int rate = 16000, frames = rate * seconds;
    QByteArray d;
    auto le32 = [&](quint32 v) { char b[4]; qToLittleEndian(v, b); d.append(b, 4); };
    auto le16 = [&](quint16 v) { char b[2]; qToLittleEndian(v, b); d.append(b, 2); };
    d.append("RIFF", 4);
    le32(36 + frames * 2);
    d.append("WAVEfmt ", 8);
    le32(16);
    le16(1);
    le16(1);
    le32(rate);
    le32(rate * 2);
    le16(2);
    le16(16);
    d.append("data", 4);
    le32(frames * 2);
    for (int i = 0; i < frames; ++i)
        le16(quint16(qint16((i % 100) * 100 - 5000)));
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(d) == d.size();
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    QTemporaryDir tmp;

    // ---- TRANSCRIPTION-6
    const QString wav = tmp.path() + QStringLiteral("/a.wav");
    check(writeWav(wav, 20), QStringLiteral("(a 20 s recording)"));
    QVector<float> out;
    QString err;
    check(qb::wav::readMono16k(wav, &out, &err) && out.size() == 16000 * 20, QStringLiteral("the reader reads it (as before)"), err);
    std::atomic<bool> cancel{true};
    out.clear();
    err = QStringLiteral("old");
    check(!qb::wav::readMono16k(wav, &out, &err, &cancel) && out.isEmpty() && err.isEmpty(),
          QStringLiteral("TRANSCRIPTION-6: with the cancel flag set the reading ends with nothing and no message"), err);
    cancel = false;
    check(qb::wav::readMono16k(wav, &out, &err, &cancel) && out.size() == 16000 * 20, QStringLiteral("... and with the flag clear it reads"));

    // ---- TRANSCRIPTION-13
    using namespace transcriptionmodel;
    check(addressSpaceLimit(0) >= (8LL << 30) && addressSpaceLimit(3LL << 30) >= 3 * (3LL << 30) + (6LL << 30),
          QStringLiteral("TRANSCRIPTION-13: the address space allowed follows the model's size"));
    check(cpuSecondsLimit(60) >= 60 && cpuSecondsLimit(300) > cpuSecondsLimit(60), QStringLiteral("... the processor time follows the time allowed"));
    {
        // a program that reports its limits instead of loading a model
        const QString script = tmp.path() + QStringLiteral("/fake-check.sh");
        QFile s(script);
        s.open(QIODevice::WriteOnly);
        s.write("#!/bin/sh\necho \"OK as=$(ulimit -v) cpu=$(ulimit -t) nice=$(nice)\"\n");
        s.close();
        QFile::setPermissions(script, QFile::permissions(script) | QFile::ExeOwner);
        const QString model = tmp.path() + QStringLiteral("/model.bin");
        QFile m(model);
        m.open(QIODevice::WriteOnly);
        m.write(QByteArray(1 << 20, 'x'));
        m.close();
        Check c;
        Outcome got;
        bool done = false;
        QObject::connect(&c, &Check::finished, [&](const Outcome &o) { got = o; done = true; });
        c.start(script, model, wav, 60);
        QElapsedTimer t;
        t.start();
        while (!done && t.elapsed() < 20000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        const qint64 wantAs = addressSpaceLimit(1 << 20) / 1024;
        check(done && got.ok && got.text.contains(QStringLiteral("as=%1 ").arg(wantAs)) && got.text.contains(QStringLiteral("cpu=%1 ").arg(cpuSecondsLimit(60))),
              QStringLiteral("TRANSCRIPTION-13: the check process runs with the address space and processor time limits"), got.text + got.error);
        check(done && got.text.contains(QStringLiteral("nice=19")), QStringLiteral("... and at the lowest priority"), got.text);
    }

    // ---- 0.108.0: the check in a service of the program (Android's way) is gone from the Linux line
    {
        QFile h(QStringLiteral(QB_TEST_SOURCE_DIR "/../src/core/AsrCheck.h"));
        const QString text = h.open(QIODevice::ReadOnly) ? QString::fromUtf8(h.readAll()) : QString();
        check(!text.isEmpty() && !text.contains(QLatin1String("asrCheckServiceWork")) && !text.contains(QLatin1String("Android")),
              QStringLiteral("no service check of the Android program is left"));
    }
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
