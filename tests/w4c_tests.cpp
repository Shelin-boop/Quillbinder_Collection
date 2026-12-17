// Windows port, step W4c (2026-11-12): the add-on "Speech Transcription" on the system it was built for. Runs on
// Linux (the AppImage's add-on, <build>/addons-dist/speech-transcription.qbpkg) and on the Windows runner (the Windows
// add-on, QB_TEST_SPEECH_PACKAGE, built by packaging/windows/win-addons.sh with whisper.cpp for the processor only).
//   - the package installs; its files are there (the engine, whisper.cpp with a compute module per processor
//     generation, Qt Multimedia, the test recording, the licenses); on Windows no graphics-card module
//   - the tool is loaded from the installed add-on
//   - with a real model (QB_SPEECH_MODEL_FILE, whisper.cpp's ggml-tiny.bin is enough): the model check passes (the
//     engine and whisper.cpp load from the add-on, the test recording is heard), and a recording from a file is
//     written as text. The program's data folder, the model and the recording sit in folders whose names have
//     letters such as "ü" (a writer's name in C:\Users\...): on Linux this test sets them so itself; on the runner
//     packaging/windows/win-tests.sh gives the data folder such a name (QB_DATA_DIR).
// Without QB_SPEECH_MODEL_FILE the model checks are reported as not run. Exit code = number of failed checks.
//
//   QB_SPEECH_MODEL_FILE=ggml-tiny.bin xvfb-run -a ./qb_w4c_tests /tmp/shots
#include "AppInfo.h"
#include "compile/PluginManager.h"
#include "core/Addons.h"
#include "core/AiEngine.h"
#include "core/Paths.h"
#include "tools/ToolApi.h"
#include "ui/ToolHost.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>
#include <functional>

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

static void note(const QString &text)
{
    std::printf("      (%s)\n", qPrintable(text));
    std::fflush(stdout);
}

static bool waitFor(const std::function<bool()> &done, int ms)
{
    QElapsedTimer t;
    t.start();
    while (!done()) {
        if (t.elapsed() > ms)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QTest::qWait(20);
    }
    return true;
}

static QObject *speechTool()
{
    for (tools::ToolInterface *t : compile::PluginManager::instance().tools())
        if (t->id() == QLatin1String("speech-transcription"))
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

static QString readText(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

static bool hasNonAscii(const QString &s)
{
    for (const QChar c : s)
        if (c.unicode() > 127)
            return true;
    return false;
}

int main(int argc, char **argv)
{
    // a folder whose name has letters outside ASCII, as in C:\Users\Jürgen
    QTemporaryDir tmp;
    const QString odd = tmp.path() + QStringLiteral("/Pr\u00fcfung \u00c4 \u00df");
    QDir().mkpath(odd);
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 340) the data folder is the app's own; a test build takes QB_DATA_DIR (src/core/Paths.h)
    qputenv("QB_DATA_DIR", (odd + QLatin1String("/data")).toUtf8());
#endif
#ifndef Q_OS_WIN
    qputenv("HOME", odd.toUtf8());
    qputenv("XDG_CONFIG_HOME", (odd + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (odd + QLatin1String("/data")).toUtf8());
#endif
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_SPEECH_FAST", "1");             // a recording from a file runs faster than real time
    const QString buildDir = QStringLiteral(QB_TEST_BUILD_DIR);
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderW4cTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderW4cTest"));
    QApplication app(argc, argv);

    const QString data = qb::dataDir();
    note(QStringLiteral("data folder: %1").arg(data));
    check(hasNonAscii(data), QStringLiteral("(the program's data folder has letters outside ASCII in its name)"), data);

    // ================================================================ the package
#ifdef Q_OS_WIN
    const QString pkg = qEnvironmentVariable("QB_TEST_SPEECH_PACKAGE",
                                             buildDir + QStringLiteral("/addons-dist/speech-transcription-windows.qbpkg"));
#else
    const QString pkg = qEnvironmentVariable("QB_TEST_SPEECH_PACKAGE",
                                             buildDir + QStringLiteral("/addons-dist/speech-transcription.qbpkg"));
#endif
    if (addons::compareVersions(QStringLiteral(QB_APP_VERSION), QStringLiteral("0.100.0")) < 0)
        qputenv("QB_TEST_APP_VERSION", "0.100.0");   // the add-on needs 0.100.0 (TRANSCRIPTION-8): before the version is raised
    const addons::PackageInfo info = addons::inspect(pkg);
    QStringList log;
    QString err;
    bool restart = false;
    const bool installed = info.isValid() && addons::install(pkg, &log, &err, &restart);
#ifdef Q_OS_WIN
    check(installed && info.manifest.platform == QLatin1String("windows-x64"),
          QStringLiteral("the Windows add-on \"Speech Transcription\" installs (built for windows-x64)"),
          pkg + QLatin1String(": ") + info.error + err + QLatin1String(" platform ") + info.manifest.platform);
#elif defined(Q_OS_ANDROID)
    check(installed && info.manifest.platform == QLatin1String("android-x86_64"),
          QStringLiteral("the Android part \"Speech Transcription\" installs (built for the tablet: android-x86_64)"),
          pkg + QLatin1String(": ") + info.error + err + QLatin1String(" platform ") + info.manifest.platform);
#else
    check(installed, QStringLiteral("the add-on \"Speech Transcription\" installs"), pkg + QLatin1String(": ") + info.error + err);
#endif
    const QString dir = addons::contentDirs(QStringLiteral("speech")).value(0);
    QStringList missing;
#ifdef Q_OS_WIN
    // (Windows 0.100.0) as on Linux since 1.10: recognition is in the AI Engine package, not inside this add-on
    const char *const files[] = {"../plugins/qb-speech.dll", "qb-speech-impl.dll", "Qt6Multimedia.dll", "samples/jfk.wav",
                                 "licenses/README.txt", "licenses/Qt-LGPL-3.0.txt", "licenses/GPL-3.0.txt"};
#elif defined(Q_OS_ANDROID)
    // (Android 0.106.0, item 340) Qt Multimedia is the app's own (packaging/android/android-speech.sh)
    const char *const files[] = {"../plugins/libqb-speech.so", "libqb-speech-impl.so", "samples/jfk.wav", "licenses/README.txt"};
#else
    const char *const files[] = {"../plugins/libqb-speech.so", "libqb-speech-impl.so", "lib/libQt6Multimedia.so.6",
                                 "samples/jfk.wav", "licenses/README.txt", "licenses/Qt-LGPL-3.0.txt"};
#endif
    for (const char *f : files)
        if (!QFileInfo::exists(dir + QLatin1Char('/') + QLatin1String(f)))
            missing << QLatin1String(f);
    check(!dir.isEmpty() && missing.isEmpty(),
          QStringLiteral("its files: the tool, the engine, Qt Multimedia, the test recording, the licenses"),
          dir + QLatin1String(" missing: ") + missing.join(QLatin1String(", ")));
    const QString readme = readText(dir + QStringLiteral("/licenses/README.txt"));
    const QStringList modules = QDir(dir + QStringLiteral("/lib")).entryList({QStringLiteral("*ggml-cpu-*")}, QDir::Files);
    check(readme.contains(QLatin1String("AI Engine")) && readme.contains(QLatin1String("Qt Multimedia")) && modules.isEmpty(),
          QStringLiteral("1.10: the license notes say the recognition is in the AI Engine add-on; no compute modules in this add-on"),
          modules.join(QLatin1Char(' ')));
    note(QStringLiteral("compute modules: %1").arg(modules.join(QLatin1Char(' '))));

    // ================================================================ the tool
    compile::PluginManager::instance().load();
    toolhost::host().attachTools(); // as the window does at its start (no window here)
    QObject *tool = speechTool();
    check(tool != nullptr, QStringLiteral("the writing tool \"Speech Transcription\" is loaded from the installed add-on"),
          compile::PluginManager::instance().messages().join(QLatin1String("; ")));

    // ================================================================ a real model
    const QString model = qEnvironmentVariable("QB_SPEECH_MODEL_FILE");
    if (tool && QFileInfo::exists(model)) {
        const QString models = odd + QStringLiteral("/Modelle \u00fc");
        const QString copy = models + QStringLiteral("/ggml-tiny \u00fc.bin");
        QDir().mkpath(models);
        QFile::remove(copy);
        QFile::copy(model, copy);
        const QString texts = odd + QStringLiteral("/Transkripte \u00fc");
        toolhost::host().setSetting(QStringLiteral("speech-transcription"), QStringLiteral("folder"), texts);
        toolhost::host().setSetting(QStringLiteral("speech-transcription"), QStringLiteral("device"), QStringLiteral("cpu"));
        toolhost::host().setSetting(QStringLiteral("speech-transcription"), QStringLiteral("main"), QStringLiteral("en"));
        // 0.100.0: the model comes through the add-on "Transcription Model" (a file in a folder named with "\u00fc")
        QDir().mkpath(odd + QStringLiteral("/Inhalt/transcription-model"));
        qputenv("QB_TOOL_DATA", (odd + QStringLiteral("/Inhalt")).toUtf8());
        toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("file"), copy);
        toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("size"), QFileInfo(copy).size());
        toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("mtime"),
                                    QFileInfo(copy).lastModified().toMSecsSinceEpoch());
        toolhost::host().setSetting(QStringLiteral("transcription-model"), QStringLiteral("checked"), true);
        QElapsedTimer t;
        t.start();
        const QString installedFile = callString(tool, "installedModelFile");
        check(installedFile == copy && QFileInfo::exists(installedFile),
              QStringLiteral("a model in a folder named with \"\u00fc\" is found through the add-on"), installedFile);

        // a recording from a file, as the microphone would deliver it
        const QString wav = odd + QStringLiteral("/Aufnahme \u00e4.wav");
        QFile::remove(wav);
        QFile::copy(dir + QStringLiteral("/samples/jfk.wav"), wav);
        bool started = false;
        t.restart();
        QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav));
        const QString file = callString(tool, "recordingFile");
        waitFor([tool] { return !callBool(tool, "isBusy"); }, 600000);
        bool transcribing = false;
        // (Windows 0.100.0) since Speech Transcription 1.11 a recording is "<date time>.wav" in the transcription folder, and its
        // text goes beside the recording that is transcribed: that copy, not the file it was recorded from
        const QString recorded = QFileInfo(file).absolutePath() + QLatin1Char('/') + QFileInfo(file).completeBaseName() + QStringLiteral(".wav");
        QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, transcribing), Q_ARG(QString, recorded));
        waitFor([tool] { return !callBool(tool, "isBusy"); }, 600000);
        // (Windows 0.100.0) the text may reach the file a moment after the tool is no longer busy
        waitFor([&] { return !readText(file).trimmed().isEmpty(); }, 20000);
        const QString text = readText(file);
        QStringList inFolder;   // (for a failure: what the transcription folder holds)
        for (const QFileInfo &fi : QDir(texts).entryInfoList(QDir::Files))
            inFolder << QStringLiteral("%1 (%2)").arg(fi.fileName()).arg(fi.size());
        // (Windows 0.100.0) for a failure: the engine's own reason and the devices it found
        QString engineErr;
        const bool engineOk = ai::Engine::instance().ensureLoaded(&engineErr);
        check(started && file.startsWith(texts) && text.contains(QLatin1String("country"), Qt::CaseInsensitive),
              QStringLiteral("a recording is written as text into the transcription folder named with \"\u00fc\""),
              QStringLiteral("started %1, file %2, last error %3: %4; engine %5 from %6 (%7), %8 device(s)")
                  .arg(int(started)).arg(file, callString(tool, "lastError"), text)
                  .arg(int(engineOk)).arg(ai::Engine::instance().libraryPath(), engineErr)
                  .arg(ai::Engine::instance().knownDevices().size())
                  + QStringLiteral("; the folder holds: ") + inFolder.join(QLatin1String(", ")));
        note(QStringLiteral("recording (%1 s): %2").arg(t.elapsed() / 1000).arg(text.simplified()));
    } else {
        note(QStringLiteral("model checks not run (QB_SPEECH_MODEL_FILE not set or not there)"));
    }

    std::printf("%d failure(s)\n", failures);
    return failures;
}
