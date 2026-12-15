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
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 340) an app starts no program on Android: the check runs in the app's own service process (item 161, checked
    // below), at the lowest priority and first to be stopped when memory runs short (ai::runAsrCheckService)
    std::printf("SKIP  TRANSCRIPTION-13: the limits of a started check program: Android starts none; the check runs in the app's service (161, below)\n");
#elif defined(Q_OS_UNIX)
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
#endif

    // ---- 1.0 (item 161): the check in the program's service (Android); the files of its folder are the same on every system
    {
        const QString dir = tmp.path() + QStringLiteral("/asr-check");
        QDir().mkpath(dir);
        QFile r(dir + QStringLiteral("/request.json"));
        r.open(QIODevice::WriteOnly);
        r.write(QByteArray("{\"model\": \"") + (tmp.path() + QStringLiteral("/no-such-model.bin")).toUtf8() + "\", \"wav\": \"" + wav.toUtf8() + "\"}");
        r.close();
        int code = -1;
        const QString line = qb::ai::asrCheckServiceWork(dir, &code);
        QFile pid(dir + QStringLiteral("/pid"));
        check(pid.open(QIODevice::ReadOnly) && pid.readAll().trimmed().toLongLong() == QCoreApplication::applicationPid(),
              QStringLiteral("161: the service's process writes its process id first"));
        pid.close();   // (Windows cannot remove a file that is open: the folder is emptied below)
        check(line.startsWith(QLatin1String("ERROR ")) && code == 1 && !QFile::exists(r.fileName()),
              QStringLiteral("... runs the check of the request once (the request is gone) and answers with its reason"), line);
        QString got;
        check(Check::serviceState(dir, 0, &got) == Check::ServiceState::Result && got == line,
              QStringLiteral("... and the add-on reads the result's line"), got);
        check(qb::ai::asrCheckServiceWork(dir, &code).startsWith(QLatin1String("ERROR ")) && code == 1,
              QStringLiteral("... a service started again without a request answers with an error, never an old result"));
        QDir(dir).removeRecursively();
        QDir().mkpath(dir);
        check(Check::serviceState(dir, 1000, &got) == Check::ServiceState::Running,
              QStringLiteral("... no process id yet: the service is starting"));
        check(Check::serviceState(dir, 61000, &got) == Check::ServiceState::NotStarted,
              QStringLiteral("... no process id after a minute: the service did not start"));
        pid.open(QIODevice::WriteOnly);
        pid.write(QByteArray::number(QCoreApplication::applicationPid()));
        pid.close();
        check(Check::serviceState(dir, 61000, &got) == Check::ServiceState::Running,
              QStringLiteral("... its process is there: the check runs"));
#ifdef Q_OS_UNIX
        // a process that is gone (it ended on the file: a crash, or the system stopped it): a shell that told its id and ended
        QProcess sh;
        sh.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QStringLiteral("echo $$")});
        sh.waitForFinished(10000);
        const qint64 deadPid = sh.readAllStandardOutput().trimmed().toLongLong();
        pid.open(QIODevice::WriteOnly);
        pid.write(QByteArray::number(deadPid));
        pid.close();
        check(deadPid > 0 && Check::serviceState(dir, 1000, &got) == Check::ServiceState::Ended,
              QStringLiteral("... its process is gone without a result: it ended on the file"), QString::number(deadPid));
        QFile res(dir + QStringLiteral("/result.json"));
        res.open(QIODevice::WriteOnly);
        res.write("{\"line\": \"OK a b c\"}");
        res.close();
        check(Check::serviceState(dir, 1000, &got) == Check::ServiceState::Result && got == QLatin1String("OK a b c"),
              QStringLiteral("... a result written in the last moment is taken all the same"), got);
#endif
    }
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
