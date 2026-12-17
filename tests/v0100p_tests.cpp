// Scripted run for 0.100.0, the fixes of the audit of Speech Transcription and the add-on "Transcription Model" (TRANSCRIPTION-1 to -15):
// the model check never touches the program loader's state, a failed transcription keeps the recording, Record is refused visibly while a
// text is written, the WAV reader and the WAV writer do not trust their input, Cancel stops the model, a queue goes on past a recording that
// cannot start, a model file of one's own counts only unchanged, the manifests and the pinned address.
// Needs <build>/tool-plugins, <build>/tests/fake-ai-engine and <build>/quillbinder.
//
//   xvfb-run -a ./qb_v0100p_tests /tmp/shots
#include "qbtest_child.h"
#include "engine_names.h"
#include "AppInfo.h"
#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/AsrCheck.h"
#include "core/Paths.h"
#include "core/ProjectTemplates.h"
#include "core/WavRead.h"
#include "speech_test_model.h"
#include "speech-transcription/SpeechLogic.h"
#include "tools/ToolApi.h"
#include "ui/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/ToolHost.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QToolButton>
#include <QtEndian>
#include <cmath>
#include <cstdio>

using namespace qb;

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(3000)));
    }
    std::fflush(stdout);
}
static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}
template <typename F>
static bool waitFor(F cond, int ms)
{
    QElapsedTimer t;
    t.start();
    while (!cond() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(20);
    }
    return cond();
}
static QObject *toolObject(const QString &id)
{
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (t->id() == id)
#ifdef Q_OS_ANDROID
            // (Android 0.106.0, the Android phase: v0100p found no tool though it was loaded) a cast across the plug-in's library
            // does not hold on the tablet: the program's own record of the tool's object, as the system test has it (cs_common.cpp)
            return compile::PluginManager::instance().toolObject(t);
#else
            return dynamic_cast<QObject *>(t);
#endif
    return nullptr;
}
static bool callBool(QObject *o, const char *slot)
{
    bool r = false;
    QMetaObject::invokeMethod(o, slot, Qt::DirectConnection, Q_RETURN_ARG(bool, r));
    return r;
}
static QString callString(QObject *o, const char *slot)
{
    QString r;
    QMetaObject::invokeMethod(o, slot, Qt::DirectConnection, Q_RETURN_ARG(QString, r));
    return r;
}
static QString readAll(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
static QByteArray readBytes(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// ---- WAV files built by hand
static void put32(QByteArray &h, quint32 v) { char b[4]; qToLittleEndian(v, b); h.append(b, 4); }
static void put16(QByteArray &h, quint16 v) { char b[2]; qToLittleEndian(v, b); h.append(b, 2); }
// a WAV with the given description; `sound` is the data chunk's content
static QByteArray wavBytes(quint16 format, quint16 channels, quint32 rate, quint16 bits, const QByteArray &sound)
{
    QByteArray h("RIFF");
    put32(h, 36 + quint32(sound.size()));
    h.append("WAVEfmt ");
    put32(h, 16);
    put16(h, format);
    put16(h, channels);
    put32(h, rate);
    put32(h, rate * channels * (bits / 8));
    put16(h, quint16(channels * (bits / 8)));
    put16(h, bits);
    h.append("data");
    put32(h, quint32(sound.size()));
    h.append(sound);
    return h;
}
static bool writeFile(const QString &file, const QByteArray &data)
{
    QFile f(file);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
// speech and silence, 16 kHz mono 16 bit
static bool writeWav(const QString &file, int speechParts)
{
    QVector<float> s;
    for (int p = 0; p < speechParts; ++p) {
        for (int i = 0; i < 16000 * 2; ++i)
            s << 0.25f * std::sin(2 * float(M_PI) * 220.f * float(s.size()) / 16000.f);
        for (int i = 0; i < 16000 * 1; ++i)
            s << 0.0f;
    }
    QByteArray pcm(s.size() * 2, Qt::Uninitialized);
    for (int i = 0; i < s.size(); ++i)
        qToLittleEndian(qint16(s[i] * 32767), pcm.data() + 2 * i);
    return writeFile(file, wavBytes(1, 1, 16000, 16, pcm));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    const QString buildDir = QStringLiteral(QB_TEST_BUILD_DIR);
    qputenv("QB_AI_ENGINE_LIB", (buildDir + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "")).toUtf8());
    qputenv("QB_PLUGIN_PATH", (buildDir + QStringLiteral("/tool-plugins")).toUtf8());
    qputenv("QB_SPEECH_DIR", (buildDir + QStringLiteral("/tool-plugins/speech")).toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100pTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100pTest"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    const QString outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    const QString src = QStringLiteral(QB_TEST_SOURCE_DIR);

    // ================================================================ TRANSCRIPTION-1: a model check never touches the loader's state
    {
        const QString program = buildDir + QStringLiteral("/quillbinder");
        QTemporaryDir area;
        const QString data = area.path() + QStringLiteral("/data");
        qputenv("XDG_DATA_HOME", data.toUtf8());
        QDir().mkpath(addons::coreRoot());
        const QString state = addons::coreRoot() + QStringLiteral("/state.json");
        writeFile(state, QByteArray("{\"active\":\"99.0.0\",\"previous\":\"\",\"attempts\":0}\n"));
        const QByteArray before = readBytes(state);
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("XDG_DATA_HOME"), data);
        env.insert(QStringLiteral("APPDIR"), area.path());   // as inside an AppImage: the loader looks at its state
        env.insert(QStringLiteral("QB_NO_UPDATE_CHECK"), QStringLiteral("1"));
        p.setProcessEnvironment(env);
        p.start(qbtest::program(program), {QStringLiteral("--check-asr-model"), area.path() + QStringLiteral("/none.bin"), area.path() + QStringLiteral("/none.wav")});
        const bool done = p.waitForFinished(60000);
        const QString out = QString::fromUtf8(p.readAllStandardOutput());
        check(done && out.startsWith(QLatin1String("ERROR ")),
              QStringLiteral("the program answers --check-asr-model itself, with an installed program update on record"), out);
        check(readBytes(state) == before,
              QStringLiteral("... and the loader's state.json is untouched (the update is not switched off)"), QString::fromUtf8(readBytes(state)));
        qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
        const QString main = readAll(src + QStringLiteral("/src/main.cpp"));
        const qsizetype at = main.indexOf(QLatin1String("\"--check-asr-model\""));
        const qsizetype loader = main.indexOf(QLatin1String("maybeRunInstalledCore(argc"));
        check(at > 0 && loader > at, QStringLiteral("main() handles the option before the loader looks at its state"));
        const QString tm = readAll(src + QStringLiteral("/plugins/tools/transcription-model/TranscriptionModel.cpp"));
        check(tm.contains(QLatin1String("APPIMAGE")) && tm.contains(QLatin1String("setStandardErrorFile"))
                  && tm.contains(QLatin1String("oom_score_adj")),
              QStringLiteral("the add-on starts the check through the AppImage, drops its error output and gives it a low rank"));
    }

    // ================================================================ TRANSCRIPTION-6: the WAV reader
    {
        QTemporaryDir d;
        const QString f = d.path() + QStringLiteral("/t.wav");
        QVector<float> out;
        QString err;
        // bits per sample 0 (division by zero before)
        writeFile(f, wavBytes(1, 1, 16000, 0, QByteArray(1000, 'x')));
        check(!wav::readMono16k(f, &out, &err) && !err.isEmpty(), QStringLiteral("a header with 0 bits per sample is refused, not divided by"), err);
        // a chunk length of 2^31 or more before the data (a negative int before)
        QByteArray big("RIFF");
        put32(big, 100);
        big.append("WAVEfmt ");
        put32(big, 16);
        put16(big, 1);
        put16(big, 1);
        put32(big, 16000);
        put32(big, 32000);
        put16(big, 2);
        put16(big, 16);
        big.append("junk");
        put32(big, 0xfffffff0u);
        big.append(QByteArray(100, 'x'));
        writeFile(f, big);
        QElapsedTimer t;
        t.start();
        check(!wav::readMono16k(f, &out, &err) && t.elapsed() < 5000, QStringLiteral("a chunk length beyond the file ends the reading, no hang or crash"), err);
        // a fmt chunk cut off at the end
        QByteArray cut = wavBytes(1, 1, 16000, 16, QByteArray(100, 'x'));
        cut.truncate(20);
        writeFile(f, cut);
        check(!wav::readMono16k(f, &out, &err), QStringLiteral("a file cut off inside its description is refused"), err);
        // 64 bit float: a sine of 0.5
        QByteArray sound;
        for (int i = 0; i < 16000; ++i) {
            const double v = 0.5 * std::sin(2 * M_PI * 440.0 * i / 16000.0);
            char b[8];
            quint64 u;
            memcpy(&u, &v, 8);
            qToLittleEndian(u, b);
            sound.append(b, 8);
        }
        writeFile(f, wavBytes(3, 1, 16000, 64, sound));
        const bool ok = wav::readMono16k(f, &out, &err);
        float peak = 0;
        for (float v : out)
            peak = qMax(peak, qAbs(v));
        check(ok && out.size() == 16000 && peak > 0.45f && peak < 0.55f, QStringLiteral("a 64 bit float WAV is read (it was silence)"), err);
        // 24 bit stereo 48 kHz: a third of the frames
        QByteArray st;
        for (int i = 0; i < 48000; ++i)
            for (int c = 0; c < 2; ++c) {
                const qint32 v = qint32(0.5 * 8388607 * std::sin(2 * M_PI * 440.0 * i / 48000.0));
                st.append(char(v & 0xff));
                st.append(char((v >> 8) & 0xff));
                st.append(char((v >> 16) & 0xff));
            }
        writeFile(f, wavBytes(1, 2, 48000, 24, st));
        const bool ok2 = wav::readMono16k(f, &out, &err);
        check(ok2 && qAbs(out.size() - 16000) <= 1 && qAbs(out[40] - 0.5f * std::sin(2 * float(M_PI) * 440.f * 40 / 16000.f)) < 0.05f,
              QStringLiteral("24 bit stereo at 48 kHz becomes 16 kHz mono"), QString::number(out.size()));
        // 16 bit mono 16 kHz: as it is
        writeWav(f, 1);
        check(wav::readMono16k(f, &out, &err) && out.size() == 48000, QStringLiteral("16 kHz mono is taken as it is"), QString::number(out.size()));
        QVector<float> viaCheck;
        check(ai::readWav16k(f, &viaCheck, &err) && viaCheck.size() == 48000, QStringLiteral("the model check reads through the same reader"));
        writeFile(f, wavBytes(1, 40, 16000, 16, QByteArray(1000, 'x')));
        check(!wav::readMono16k(f, &out, &err), QStringLiteral("40 channels are refused"), err);
    }

    // ================================================================ TRANSCRIPTION-5: the WAV writer does not ignore a failed write
    {
        speech::WavWriter w;
        QString err;
        const bool opened = QFileInfo::exists(QStringLiteral("/dev/full")) ? w.open(QStringLiteral("/dev/full"), &err) : false;
        if (QFileInfo::exists(QStringLiteral("/dev/full")))
            check(!opened && !err.isEmpty(), QStringLiteral("a recording file on a full drive is refused at once, with the reason"), err);
        QTemporaryDir d;
        speech::WavWriter good;
        const float samples[1600] = {};
        check(good.open(d.path() + QStringLiteral("/a.wav"), &err) && good.write(samples, 1600) && !good.failed(),
              QStringLiteral("a writer on a good drive reports no error"), err);
        good.close();
        check(QFileInfo(d.path() + QStringLiteral("/a.wav")).size() == 44 + 3200, QStringLiteral("... and the file holds the header and the sound"));
    }

    // ================================================================ the manifests, the address, the interface guard (sources)
    {
        for (const char *id : {"speech-transcription", "transcription-model"}) {
            const QJsonObject m = QJsonDocument::fromJson(readBytes(src + QStringLiteral("/addons/") + QLatin1String(id) + QStringLiteral("/manifest.json"))).object();
            check(m.value(QStringLiteral("minApp")).toString() == QLatin1String("0.100.0"),
                  QStringLiteral("the manifest of %1 needs 0.100.0").arg(QLatin1String(id)), m.value(QStringLiteral("minApp")).toString());
        }
        const QString tool = readAll(src + QStringLiteral("/plugins/tools/speech-transcription/SpeechTool.cpp"));
        check(tool.contains(QLatin1String("hostSupported()")) && tool.contains(QLatin1String("apiVersion() >= 140")),
              QStringLiteral("Speech Transcription 1.11 refuses to work on a program without interface 1.4, and leaves the settings of 1.10"));
        const QString commit = QStringLiteral("5359861c739e955e79d9a303bcbc70fb988958b1");
        const QString url = QStringLiteral("https://huggingface.co/ggerganov/whisper.cpp/resolve/") + commit + QStringLiteral("/ggml-large-v3-turbo-q8_0.bin");
        check(readAll(src + QStringLiteral("/resources/ai/models.json")).contains(url) && speech::downloadUrl(*speech::catalogEntry(QStringLiteral("large-v3-turbo-q8"))) == url,
              QStringLiteral("the model's address names the pinned commit of whisper.cpp's files"), speech::officialBase());
        const QString sources = readAll(src + QStringLiteral("/tools/models/models-6-sources.json"));
        check(sources.contains(commit), QStringLiteral("... the commit of the models-6 pins"));
        const QJsonObject offi = QJsonDocument::fromJson(readBytes(src + QStringLiteral("/official-addons/transcription-model.json"))).object();
        check(readAll(src + QStringLiteral("/addons/transcription-model/manifest.json")).contains(QLatin1String("\"android\"")),
              QStringLiteral("Transcription Model is offered for Android too (1.0, item 161)"));
    }

    // ================================================================ the tool at work (the fake AI engine)
    QTemporaryDir work;
    templates::Info blank;
    for (const auto &t : templates::all())
        if (t.id == QLatin1String("blank"))
            blank = t;
    QString err;
    auto proj = templates::createProject(blank, work.path(), QStringLiteral("Dictation"), &err);
    check(bool(proj), QStringLiteral("(project made)"));
    if (!proj)
        return failures;
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.save();
    theme::apply();
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 340) on the tablet Speech Transcription is a part that comes as a package (the app installs it from its
    // assets at a version's first start): the suites' app installs this build's package of it (packaging/android/android-addons.sh)
    {
        qunsetenv("QB_SPEECH_DIR");
        QStringList log;
        QString err;
        bool restart = false;
        check(addons::install(QStringLiteral(QB_TEST_BUILD_DIR "/addons-dist/speech-transcription.qbpkg"), &log, &err, &restart),
              QStringLiteral("Android: the part Speech Transcription installs from its package"), err);
    }
#endif
    compile::PluginManager::instance().load();
    QObject *tool = toolObject(QStringLiteral("speech-transcription"));
    if (!tool) {
        check(false, QStringLiteral("(the tool is loaded)"), compile::PluginManager::instance().messages().join(QLatin1String("; ")));
        return failures;
    }
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.move(0, 0);
    w.resize(1400, 860);
    w.show();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QStringLiteral("(project open)"));
    settle(500);
    const QString audio = home.path() + QStringLiteral("/speech.wav");
    writeWav(audio, 2);
    qputenv("QB_SPEECH_FAST", "1");
    QWidget *panel = w.findChild<QWidget *>(QStringLiteral("speechPanel"));
    check(panel != nullptr, QStringLiteral("(the Transcriptions tab is there)"));
    if (!panel)
        return failures;
    auto recordOnce = [&]() -> QString {
        bool started = false;
        QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, audio));
        const QString text = callString(tool, "recordingFile");
        waitFor([tool] { return !callBool(tool, "isBusy"); }, 60000);
        settle(400);
        return started ? text.left(text.size() - 4) + QStringLiteral(".wav") : QString();
    };
    auto transcribe = [&](const QString &wav) {
        bool started = false;
        QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav));
        return started;
    };
    auto textOf = [](const QString &wav) { return wav.left(wav.size() - 4) + QStringLiteral(".txt"); };

    // ---- F1 (the tablet case A-S01): Record only goes on while the window's thread stands still, as Android's Qt stops it
    // while the app is away (the screen off); the recording runs in a thread of its own
    {
        const QString longer = home.path() + QStringLiteral("/longer.wav");
        writeWav(longer, 2);   // 6 s
        qunsetenv("QB_SPEECH_FAST");   // in real time, as from the microphone
        bool started = false;
        QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, longer));
        const QString text = callString(tool, "recordingFile");
        const QString wav = text.left(text.size() - 4) + QStringLiteral(".wav");
        settle(600);
        const qint64 before = QFileInfo(wav).size();
        QThread::msleep(2500);   // the window's thread does nothing, not even its events
        const qint64 after = QFileInfo(wav).size();
        check(started && after - before >= 48000,
              QStringLiteral("F1: Record only goes on while the window's thread stands still (2.5 s: at least 1.5 s of sound written)"),
              QStringLiteral("%1 bytes, then %2").arg(before).arg(after));
        waitFor([tool] { return !callBool(tool, "isBusy"); }, 30000);
        settle(300);
        check(QFileInfo(wav).size() >= 44 + 32000 * 5, QStringLiteral("... and the recording has the whole 6 s"), QString::number(QFileInfo(wav).size()));
        qputenv("QB_SPEECH_FAST", "1");
    }
    const QString standard = speechtest::installCatalogModel();
    settle(300);

    // ---- a good run first: text, recording kept (the option is off)
    {
        const QString wav = recordOnce();
        const bool started = transcribe(wav);
        waitFor([tool] { return !callBool(tool, "isBusy"); }, 60000);
        settle(300);
        check(started && QFileInfo::exists(wav) && readAll(textOf(wav)).trimmed().split(QLatin1Char(' ')).size() >= 3,
              QStringLiteral("a transcription writes the text of a recording"), readAll(textOf(wav)));
    }

    // ---- TRANSCRIPTION-3: a model that does not load; the recording is deleted after its text when the option is on, but not now
    {
        const QString dir = home.path();
        QByteArray header = speechtest::turboHeader();
        QFile bad(dir + QStringLiteral("/bad.bin"));
        bad.open(QIODevice::WriteOnly);
        bad.write(header + "FAIL");
        bad.write(QByteArray(4096, 'x'));
        bad.close();
        QTemporaryDir content;
        qputenv("QB_TOOL_DATA", content.path().toUtf8());
        QDir().mkpath(content.path() + QStringLiteral("/transcription-model"));
        auto provide = [&](const QString &file) {
            const QFileInfo fi(file);
            toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("file"), file);
            toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("size"), fi.size());
            toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("mtime"), fi.lastModified().toMSecsSinceEpoch());
            toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("checked"), true);
        };
        provide(bad.fileName());
        check(callString(tool, "installedModelFile") == bad.fileName(), QStringLiteral("(the add-on's model is in use)"), callString(tool, "installedModelFile"));
        toolhost::host().setSetting(QStringLiteral("speech-transcription"), QStringLiteral("deleteRecording"), true);
        const QString wav = recordOnce();
        const bool started = transcribe(wav);
        waitFor([tool] { return !callBool(tool, "isBusy"); }, 60000);
        settle(500);
        check(started && QFileInfo::exists(wav) && !QFileInfo::exists(textOf(wav)) && !QFileInfo::exists(textOf(wav) + QStringLiteral(".part")),
              QStringLiteral("a model that does not load: no text file, no .part, the recording is NOT deleted (the option is on)"),
              QStringLiteral("wav %1 txt %2").arg(QFileInfo::exists(wav)).arg(QFileInfo::exists(textOf(wav))));
        check(!callString(tool, "lastError").isEmpty() && !callBool(tool, "isTranscribingRecording"),
              QStringLiteral("... the error is shown, the run is over"), callString(tool, "lastError"));
        QMetaObject::invokeMethod(panel, "refresh", Qt::DirectConnection);
        check(!panel->findChildren<QToolButton *>(QStringLiteral("speechTranscribeNow")).isEmpty(),
              QStringLiteral("... and the recording keeps its Transcribe button"));
        panel->grab().save(outDir + QStringLiteral("/01-failed-run.png"));

        // ---- TRANSCRIPTION-15: a queue goes on past a recording that cannot start
        toolhost::host().setSetting(QStringLiteral("speech-transcription"), QStringLiteral("deleteRecording"), false);
        QDir(content.path() + QStringLiteral("/transcription-model")).removeRecursively();   // the standard model again
        check(callString(tool, "installedModelFile") == standard, QStringLiteral("(the standard model again)"));
        const QString a = recordOnce(), c = recordOnce();
        const QString gone = home.path() + QStringLiteral("/data/does-not-exist.wav");
        qputenv("QBAI_FAKE_TRANSCRIBE_MS", "300");
        transcribe(a);
        transcribe(gone);   // waits behind a
        transcribe(c);
        // (1.0, to-do item 152) the queue is idle for a moment between two recordings (after a, before the one that cannot start,
        // and before c): on Windows' slower machines the wait ended in that gap now and then, before c was written, and the
        // checks after it met c still running. The wait is for c's text and an idle queue together
        const bool ended = waitFor([&] {
            return QFileInfo::exists(textOf(c)) && !callBool(tool, "isBusy") && !callBool(tool, "isTranscribingRecording");
        }, 60000);
        settle(800);
        qunsetenv("QBAI_FAKE_TRANSCRIBE_MS");
        check(ended && QFileInfo::exists(textOf(a)) && QFileInfo::exists(textOf(c)),
              QStringLiteral("a waiting recording that cannot start is skipped: the next one is written"),
              QStringLiteral("a %1 c %2").arg(QFileInfo::exists(textOf(a))).arg(QFileInfo::exists(textOf(c))));

        // ---- TRANSCRIPTION-10: another file of the same size is not the checked one
        QFile same(dir + QStringLiteral("/same.bin"));
        same.open(QIODevice::WriteOnly);
        same.write(header + "GOOD");
        same.write(QByteArray(4096, 'x'));
        same.close();
        QDir().mkpath(content.path() + QStringLiteral("/transcription-model"));
        provide(same.fileName());
        const bool used = callString(tool, "installedModelFile") == same.fileName();
        QFile again(same.fileName());   // replaced by a file of the same size, a moment later
        again.open(QIODevice::WriteOnly);
        again.write(header + "EVIL");
        again.write(QByteArray(4096, 'y'));
        again.close();
        QFile::setPermissions(same.fileName(), QFile::ReadOwner | QFile::WriteOwner);
        const QDateTime later = QFileInfo(same.fileName()).lastModified().addSecs(60);
        QFile touch(same.fileName());
        touch.open(QIODevice::ReadWrite);
        touch.setFileTime(later, QFileDevice::FileModificationTime);
        touch.close();
        check(used && callString(tool, "installedModelFile") == standard,
              QStringLiteral("a model file replaced by another of the same size is not used until it is checked again"),
              callString(tool, "installedModelFile"));
        QDir(content.path() + QStringLiteral("/transcription-model")).removeRecursively();
    }

    // ---- TRANSCRIPTION-4 and -12: Record while a text is written is refused visibly; Cancel stops at once
    {
        const QString wav = recordOnce();
        qputenv("QBAI_FAKE_TRANSCRIBE_MS", "4000");
        const bool started = transcribe(wav);
        settle(800);
        auto *rec = panel->findChild<QToolButton *>(QStringLiteral("speechRecord"));
        QMetaObject::invokeMethod(tool, "toggleRecording", Qt::DirectConnection);
        check(started && callBool(tool, "isTranscribingRecording") && !callBool(tool, "isRecording")
                  && callString(tool, "lastError").contains(QLatin1String("A transcription is running")),
              QStringLiteral("Record while a text is being written says why it does nothing"), callString(tool, "lastError"));
        check(rec && !rec->isEnabled() && !rec->isChecked(), QStringLiteral("... and the panel's record button is disabled, not pressed"));
        QElapsedTimer t;
        t.start();
        QMetaObject::invokeMethod(tool, "cancelTranscription", Qt::DirectConnection);
        const bool ended = waitFor([tool] { return !callBool(tool, "isBusy"); }, 20000);
        check(ended && t.elapsed() < 3000 && QFileInfo::exists(wav) && !QFileInfo::exists(textOf(wav)),
              QStringLiteral("Cancel stops the model's call at once (a piece of 4 seconds)"), QString::number(t.elapsed()));
        qunsetenv("QBAI_FAKE_TRANSCRIBE_MS");
        settle(300);
        check(rec && rec->isEnabled(), QStringLiteral("... and Record is possible again"));
    }

    delete wp;
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
