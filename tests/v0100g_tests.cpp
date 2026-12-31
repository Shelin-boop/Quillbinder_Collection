// Scripted run for 0.100.0, Speech Transcription 1.11 and the add-on "Transcription Model" (item 140): no live transcription anywhere,
// the one model (address, size, SHA-256), the hint of a failed download, Transcribe struck through without the model and enabled with it,
// cancelling a transcription, the switch of the settings of 0.99.0, the add-on's model replacing the standard one and the way back, and a
// bad model file refused without a crash. The fake AI engine stands in for the real one (tests/fakeqbai); this program also stands in
// for the program in the add-on's test transcription (--check-asr-model).
// Needs <build>/tool-plugins (the speech add-on's libraries and the add-on Transcription Model) and <build>/tests/fake-ai-engine.
//
//   xvfb-run -a ./qb_v0100g_tests /tmp/shots
#include "engine_names.h"
#include "AppInfo.h"
#include "compile/PluginManager.h"
#include "core/AiCatalog.h"
#include "core/SystemMemory.h"
#include "core/AiModelInfo.h"
#include "core/AsrCheck.h"
#include "core/BinderModel.h"
#include "core/Paths.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "core/Addons.h"
#include "speech_test_model.h"
#include "speech-transcription/SpeechLogic.h"
#include "tools/ToolApi.h"
#include "ui/AiDownloads.h"
#include "ui/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/OptionsDialog.h"
#include "ui/Theme.h"
#include "ui/ToolHost.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QStyleFactory>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QToolButton>
#include <QtEndian>
#include <cmath>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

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
            return compile::PluginManager::instance().toolObject(t);   // (Android: no dynamic_cast across the plug-in's library)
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
static QVariant speechSetting(const QString &key) { return toolhost::host().setting(QStringLiteral("speech-transcription"), key); }
static QString readAll(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

// speech and silence, 16 kHz mono
static bool writeWav(const QString &file, int speechParts)
{
    QVector<float> s;
    for (int p = 0; p < speechParts; ++p) {
        for (int i = 0; i < 16000 * 2; ++i)
            s << 0.25f * std::sin(2 * float(M_PI) * 220.f * float(s.size()) / 16000.f);
        for (int i = 0; i < 16000 * 1; ++i)
            s << 0.0f;
    }
    QFile f(file);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    const quint32 data = quint32(s.size()) * 2;
    QByteArray h("RIFF");
    auto u32 = [&h](quint32 v) { char b[4]; qToLittleEndian(v, b); h.append(b, 4); };
    auto u16 = [&h](quint16 v) { char b[2]; qToLittleEndian(v, b); h.append(b, 2); };
    u32(36 + data);
    h.append("WAVEfmt ");
    u32(16);
    u16(1);
    u16(1);
    u32(16000);
    u32(32000);
    u16(2);
    u16(16);
    h.append("data");
    u32(data);
    f.write(h);
    QByteArray pcm(int(data), Qt::Uninitialized);
    for (int i = 0; i < s.size(); ++i)
        qToLittleEndian(qint16(s[i] * 32767), pcm.data() + 2 * i);
    f.write(pcm);
    return true;
}

// a model file of the add-on's kind: a description at the start, a marker after it, some bytes
static QString writeModel(const QString &file, const QByteArray &marker, qint32 vocabulary = 51866, qint32 magic = 0x67676d6c)
{
    QByteArray h = speechtest::turboHeader();
    qToLittleEndian(magic, h.data());
    qToLittleEndian(vocabulary, h.data() + 4);
    QFile f(file);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(h + marker);
        f.write(QByteArray(4096, 'x'));
    }
    return file;
}

// the add-on's window of this run
static QWidget *modelWindow()
{
    for (QWidget *w : QApplication::topLevelWidgets())
        if (QLatin1String(w->metaObject()->className()) == QLatin1String("TranscriptionModelWindow"))
            return w;
    return nullptr;
}

int main(int argc, char **argv)
{
    // this program in the place of the program: the add-on's test transcription runs `<program> --check-asr-model <model> <wav>`
    if (argc >= 4 && QByteArray(argv[1]) == "--check-asr-model") {
        QCoreApplication core(argc, argv);
        return ai::runCheckAsrModelCommand(QString::fromLocal8Bit(argv[2]), QString::fromLocal8Bit(argv[3]));
    }
    QTemporaryDir home;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    const QString buildDir = QStringLiteral(QB_TEST_BUILD_DIR);
    qputenv("QB_AI_ENGINE_LIB", (buildDir + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI "")).toUtf8());
    qputenv("QB_PLUGIN_PATH", (buildDir + QStringLiteral("/tool-plugins")).toUtf8());
    qputenv("QB_SPEECH_DIR", (buildDir + QStringLiteral("/tool-plugins/speech")).toUtf8());
    qputenv("QB_TIMING", "1");   // 0.100.0 (STF4): the timing lines of a transcription are checked below (read once, before the first use)
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0100gTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0100gTest"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    const QString outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));

    // ================================================================ the one model: address, size, SHA-256
    {
        const ai::CatalogModel *m = ai::Catalog::builtIn().model(QStringLiteral("whisper-large-v3-turbo-q8"));
        const bool one = m && m->files.size() == 1;
        check(one && m->is(QStringLiteral("asr")) && m->files.first().name == QLatin1String("ggml-large-v3-turbo-q8_0.bin")
                  && m->files.first().size == 874188075
                  && m->files.first().sha256 == QLatin1String("317eb69c11673c9de1e1f0d459b253999804ec71ac4c23c17ecf5fbe24e259a1"),
              QStringLiteral("the program's catalog has the one speech model: file name, size 874,188,075 bytes and SHA-256"));
        qunsetenv("QB_AI_MODEL_SOURCE");
        check(one && ai::fileAddress(*m, m->files.first())
                         == QLatin1String("https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-turbo-q8_0.bin"),
              QStringLiteral("it comes from whisper.cpp's files on Hugging Face"), one ? ai::fileAddress(*m, m->files.first()) : QString());
        const int asr = ai::Catalog::builtIn().ofKinds({QStringLiteral("asr")}).size();
        check(asr == 1, QStringLiteral("no other speech model is in the catalog"), QString::number(asr));
        const QList<speech::CatalogEntry> list = speech::catalog();
        check(list.size() == 1 && list.first().file == QLatin1String("ggml-large-v3-turbo-q8_0.bin")
                  && speech::downloadUrl(list.first()) == QLatin1String("https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-turbo-q8_0.bin")
                  && list.first().approxBytes == 874188075,
              QStringLiteral("the add-on knows the same one model"));
        // no other model, no other address, no own file anywhere in the add-on's source
        QString bad;
        for (const QString &f : {QStringLiteral("SpeechTool.cpp"), QStringLiteral("SpeechTool.h"), QStringLiteral("SpeechLogic.cpp"),
                                 QStringLiteral("SpeechLogic.h")}) {
            const QString text = readAll(QStringLiteral(QB_TEST_SOURCE_DIR "/plugins/tools/speech-transcription/") + f);
            for (const char *w : {"Transcribe live", "Write into the text as I speak", "ggml-small", "ggml-large-v3.bin", "Use a File I Downloaded",
                                  "QNetworkAccessManager"})
                if (text.contains(QLatin1String(w)))
                    bad += f + QLatin1String(": ") + QLatin1String(w) + QLatin1Char(' ');
        }
        check(bad.isEmpty(), QStringLiteral("the add-on's source has no live mode, no other model, no other address, no download of its own"), bad);
    }

    // ================================================================ a failed download shows the hint
    {
        QTcpServer closed;
        closed.listen(QHostAddress::LocalHost, 0);
        const quint16 port = closed.serverPort();
        closed.close();
        qputenv("QB_AI_MODEL_SOURCE", QStringLiteral("http://127.0.0.1:%1/").arg(port).toUtf8());
        AiDownloads dl;
        bool done = false, ok = true;
        QString message;
        QObject::connect(&dl, &AiDownloads::finished, [&](const QString &, bool o, const QString &m) { done = true; ok = o; message = m; });
        dl.download(QStringLiteral("whisper-large-v3-turbo-q8"));
        waitFor([&] { return done; }, 30000);
        check(done && !ok && message.contains(QLatin1String("From Folder")) && !message.contains(QLatin1String("add-on")),
              QStringLiteral("a failed download shows the error and the way without a connection, From Folder"), message);
        done = false;
        dl.download(QStringLiteral("whisper-large-v3-turbo-q8"));   // the second try again says it
        waitFor([&] { return done; }, 30000);
        check(done && message.contains(QLatin1String("From Folder")), QStringLiteral("... also the next time"), message);
        qunsetenv("QB_AI_MODEL_SOURCE");
        speechtest::removeCatalogModel();
    }

    // ================================================================ the settings of 0.99.0 switch to the one model
    // (old keys written before the tools are attached, as an update from 0.99.0 finds them)
    for (const char *key : {"mode", "writeIntoText", "source", "otherAddress", "modelFile"})
        toolhost::host().setSetting(QStringLiteral("speech-transcription"), QString::fromLatin1(key), QStringLiteral("old"));
    toolhost::host().setSetting(QStringLiteral("speech-transcription"), QStringLiteral("model"), QStringLiteral("medium"));
    toolhost::host().setSetting(QStringLiteral("speech-transcription"), QStringLiteral("settingsVersion"), QVariant());
    const QString legacyDir = ai::legacySpeechModelsDir();
    QDir().mkpath(legacyDir);
    for (const char *name : {"ggml-medium.bin", "ggml-small.bin.part"}) {
        QFile f(legacyDir + QLatin1Char('/') + QLatin1String(name));
        f.open(QIODevice::WriteOnly);
        f.write(QByteArray(1000, 'm'));
    }

    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.save();
    theme::apply();
    // (Android 0.106.0, item 340) on the tablet Speech Transcription is a part that comes as a package (the app installs it from its
    // assets at a version's first start, with its engine in the part's folder): the suites' app installs this build's package of it
    // (packaging/android/android-addons.sh), as the app would; the engine is then the part's own
    {
        qunsetenv("QB_SPEECH_DIR");
        QStringList log;
        QString err;
        bool restart = false;
        check(addons::install(buildDir + QStringLiteral("/addons-dist/speech-transcription.qbpkg"), &log, &err, &restart),
              QStringLiteral("Android: the part Speech Transcription installs from its package"), err);
    }
    compile::PluginManager::instance().load();
    QObject *tool = toolObject(QStringLiteral("speech-transcription"));
    QObject *addon = toolObject(QStringLiteral("transcription-model"));
    check(tool != nullptr, QStringLiteral("the writing tool \"Speech Transcription\" is loaded"),
          compile::PluginManager::instance().messages().join(QLatin1String("; ")));
    check(addon != nullptr, QStringLiteral("the add-on \"Transcription Model\" is loaded (Qt only)"),
          compile::PluginManager::instance().messages().join(QLatin1String("; ")));
    if (!tool || !addon)
        return failures ? failures : 1;
    auto *ti = qobject_cast<tools::ToolInterface *>(tool);
    check(ti && ti->version() == QLatin1String("1.12") && toolhost::host().apiVersion() >= 140,
          QStringLiteral("Speech Transcription has a new version number (1.12) and asks for the interface 1.4"), ti ? ti->version() : QString());
    {
        QFile mf(QStringLiteral(QB_TEST_SOURCE_DIR "/addons/transcription-model/manifest.json"));
        const QByteArray m = mf.open(QIODevice::ReadOnly) ? mf.readAll() : QByteArray();
        check(m.contains("\"linux\"") && m.contains("\"windows\"") && m.contains("\"android\""),
              QStringLiteral("the add-on's manifest names Linux, Windows and Android (1.0, item 161: on Android the check runs in the program's service)"));
        // 161: the service of a process of its own, declared with the program's library and the argument main() handles first
        const QString manifest = readAll(QStringLiteral(QB_TEST_SOURCE_DIR "/packaging/android/package/AndroidManifest.xml"));
        const int at = manifest.indexOf(QLatin1String("quillbinder.ModelCheckService\""));
        const QString service = at < 0 ? QString() : manifest.mid(at, manifest.indexOf(QLatin1String("</service>"), at) - at);
        check(service.contains(QLatin1String("android:process=\":modelcheck\"")) && service.contains(QLatin1String("android.app.lib_name"))
                  && service.contains(QLatin1String("--check-asr-model-service")) && service.contains(QLatin1String("android:exported=\"false\"")),
              QStringLiteral("161: the app declares the check's service in a process of its own, not open to other apps"), service.left(300));
        const QString java = readAll(QStringLiteral(QB_TEST_SOURCE_DIR "/packaging/android/package/src/io/github/shelin_boop/quillbinder/ModelCheckService.java"));
        check(java.contains(QLatin1String("extends QtService")) && java.contains(QLatin1String("START_NOT_STICKY")),
              QStringLiteral("... a Qt service that Android does not start again after its process ended"));
        const QString mainSrc = readAll(QStringLiteral(QB_TEST_SOURCE_DIR "/src/main.cpp"));
        const int svc = mainSrc.indexOf(QLatin1String("kAsrCheckServiceArgument"));
        check(svc > 0 && svc < mainSrc.indexOf(QLatin1String("maybeRunInstalledCore")) && svc < mainSrc.indexOf(QLatin1String("QApplication app(")),
              QStringLiteral("... and main() runs the check there before the loader and the window"));
        const QString plugin = readAll(QStringLiteral(QB_TEST_SOURCE_DIR "/plugins/tools/transcription-model/TranscriptionModel.cpp"));
        check(!plugin.contains(QLatin1String("not supported on Android")) && plugin.contains(QLatin1String("ModelCheckService")),
              QStringLiteral("... the add-on uses it on Android instead of refusing a file of one's own"));
        QFile e(QStringLiteral(QB_TEST_SOURCE_DIR "/official-addons/transcription-model.json"));
        const QByteArray em = e.open(QIODevice::ReadOnly) ? e.readAll() : QByteArray();
        const QJsonObject entry = QJsonDocument::fromJson(em).object();
        // (Android 0.109.0, item 369 stage 3b: the Android line's entry describes the Android build alone, at its top)
        const QString androidSteps = QJsonDocument(entry.value(QStringLiteral("build")).toObject().value(QStringLiteral("steps")).toArray()).toJson();
        check(!entry.contains(QStringLiteral("windows")) && !entry.contains(QStringLiteral("android"))
                  && entry.value(QStringLiteral("commit")).toString().size() == 40
                  && androidSteps.contains(QLatin1String("qb-transcription-model")) && androidSteps.contains(QLatin1String("android-arm64")),
              QStringLiteral("the add-on is registered like the other official add-ons, for Android (its own reviewed commit and build)"));
        QString missing;
        // (the Linux and Windows scripts take every folder of addons/ that has a plugins.txt)
        if (!QFileInfo::exists(QStringLiteral(QB_TEST_SOURCE_DIR "/addons/transcription-model/plugins.txt")))
            missing += QLatin1String("plugins.txt ");
        if (!readAll(QStringLiteral(QB_TEST_SOURCE_DIR "/packaging/android/android-ci.sh")).contains(QLatin1String("libqb-transcription-model")))
            missing += QLatin1String("android-ci.sh ");
        if (!readAll(QStringLiteral(QB_TEST_SOURCE_DIR "/CMakeLists.txt")).contains(QLatin1String("qb-transcription-model")))
            missing += QLatin1String("CMakeLists.txt");
        check(missing.isEmpty(), QStringLiteral("... in the Linux, Windows and Android lists"), missing);
    }
    toolhost::host().attachTools();   // as the window does at its start: the settings are switched over
    bool old = false;
    for (const char *key : {"mode", "writeIntoText", "source", "otherAddress", "modelFile"})
        old |= speechSetting(QString::fromLatin1(key)).isValid() && !speechSetting(QString::fromLatin1(key)).toString().isEmpty();
    check(!old && speechSetting(QStringLiteral("model")).toString() == QLatin1String("whisper-large-v3-turbo-q8"),
          QStringLiteral("the settings of 0.99.0 (model, mode, address, own file, writing into the text) are switched to the one model"),
          speechSetting(QStringLiteral("model")).toString());
    {
        QStringList labels;
        for (const ai::RemovedFile &r : ai::removedModelFiles())
            labels << r.label;
        check(labels.contains(QStringLiteral("ggml-medium.bin")) && labels.contains(QStringLiteral("ggml-small.bin.part")),
              QStringLiteral("the old model files are offered for removal in the list of all models"), labels.join(QLatin1String(", ")));
    }

    // ================================================================ no live transcription in the menus and options; Transcribe struck through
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
    auto *wp = new MainWindow;
    MainWindow &w = *wp;
    w.move(0, 0);
    w.resize(1400, 860);
    w.show();
    (void)QTest::qWaitForWindowActive(&w, 2000);
    check(w.adoptProject(std::move(proj)), QStringLiteral("(project open)"));
    settle(500);
    {
        QStringList texts;
        for (const tools::Command &c : ti->commands())
            texts << c.text << c.toolTip;
        bool live = false;
        for (const QString &t : texts)
            live |= t.contains(QLatin1String("live"), Qt::CaseInsensitive);
        check(!live, QStringLiteral("no command of the tool speaks of live transcription"), texts.join(QLatin1String(" | ")));
        bool menuLive = false;
        for (QAction *a : w.findChildren<QAction *>())
            if (a->objectName().startsWith(QLatin1String("tool:speech-transcription")))
                menuLive |= a->text().contains(QLatin1String("live"), Qt::CaseInsensitive);
        check(!menuLive, QStringLiteral("... nor does a menu or toolbar entry"));
        OptionsDialog dlg(&w);
        dlg.showToolSection(QStringLiteral("speech-transcription"));
        bool found = dlg.findChild<QWidget *>(QStringLiteral("speechWriteIntoText")) || dlg.findChild<QWidget *>(QStringLiteral("speechMode"))
                     || dlg.findChild<QWidget *>(QStringLiteral("speechLive")) || dlg.findChild<QWidget *>(QStringLiteral("speechRecordOnly"));
        QString allText;
        for (QLabel *l : dlg.findChildren<QLabel *>())
            allText += l->text() + QLatin1Char('\n');
        for (QAbstractButton *b : dlg.findChildren<QAbstractButton *>())
            allText += b->text() + QLatin1Char('\n');
        check(!found && !allText.contains(QLatin1String("Transcribe live")) && !allText.contains(QLatin1String("Write into the text as I speak")),
              QStringLiteral("the options have no live mode and no \"Write into the text as I speak\""));
    }

    const QString audio = home.path() + QStringLiteral("/speech.wav");
    writeWav(audio, 2);
    qputenv("QB_SPEECH_SAMPLE", audio.toUtf8());
    QWidget *panel = w.findChild<QWidget *>(QStringLiteral("speechPanel"));
    check(panel != nullptr, QStringLiteral("(the Transcriptions tab is there)"));
    if (!panel)
        return failures;
    auto *list = panel->findChild<QListWidget *>(QStringLiteral("speechList"));
    auto transcribeButton = [&]() -> QToolButton * {
        if (!list)
            return nullptr;
        for (int i = 0; i < list->count(); ++i)
            if (QWidget *iw = list->itemWidget(list->item(i)))
                if (auto *b = iw->findChild<QToolButton *>(QStringLiteral("speechTranscribeNow")))
                    return b;
        return nullptr;
    };
    auto recordOnce = [&]() -> QString {
        bool started = false;
        QMetaObject::invokeMethod(tool, "startRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, audio));
        const QString text = callString(tool, "recordingFile");
        waitFor([tool] { return !callBool(tool, "isBusy"); }, 60000);
        settle(500);
        return started ? text.left(text.size() - 4) + QStringLiteral(".wav") : QString();
    };
    qputenv("QB_SPEECH_FAST", "1");
    speechtest::removeCatalogModel();
    const QString recWav = recordOnce();
    settle(300);
    check(!recWav.isEmpty() && QFileInfo::exists(recWav) && callBool(tool, "modelMissing"),
          QStringLiteral("without the model recording works and the model is missing"), recWav);
    QToolButton *tb = transcribeButton();
    check(tb && tb->font().strikeOut() && tb->isEnabled(), QStringLiteral("Transcribe is struck through while the model is missing"));
    panel->grab().save(outDir + QStringLiteral("/01-struck-through.png"));
    bool wrote = true, optionsSeen = false;
    QTimer options;   // (File > Options is modal: this looks at it and closes it)
    QObject::connect(&options, &QTimer::timeout, [&optionsSeen] {
        if (auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            optionsSeen = optionsSeen || QLatin1String(d->metaObject()->className()).contains(QLatin1String("OptionsDialog"));
            d->reject();
        }
    });
    options.start(300);
    QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, wrote), Q_ARG(QString, recWav));
    settle(600);
    options.stop();
    check(!wrote && optionsSeen && callString(tool, "lastError").contains(QLatin1String("model")) && !callBool(tool, "isBusy"),
          QStringLiteral("... a click does not transcribe: it opens File > Options with the page where the model is downloaded"), callString(tool, "lastError"));
    speechtest::installCatalogModel();
    settle(1800);   // the panel looks at the model now and then
    tb = transcribeButton();
    check(!callBool(tool, "modelMissing") && tb && !tb->font().strikeOut(),
          QStringLiteral("with the model Transcribe is enabled and not struck through"));
    panel->grab().save(outDir + QStringLiteral("/02-enabled.png"));

    // ================================================================ cancel
    {
        writeWav(audio, 8);
        const QString wav2 = recordOnce();
        qputenv("QBAI_FAKE_TRANSCRIBE_MS", "1500");   // each piece takes a while (the fake engine)
        QElapsedTimer t;
        t.start();
        bool started = false;
        QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav2));
        settle(1500);
        auto *cancel = panel->findChild<QPushButton *>(QStringLiteral("speechTranscribeCancel"));
        auto *bar = panel->findChild<QProgressBar *>(QStringLiteral("speechTranscribeProgress"));
        check(started && callBool(tool, "isTranscribingRecording") && cancel && bar && !bar->isHidden() && !cancel->isHidden(),
              QStringLiteral("a transcription shows its progress and a Cancel button"),
              QStringLiteral("started %1 transcribing %2").arg(started).arg(callBool(tool, "isTranscribingRecording")));
        QMetaObject::invokeMethod(tool, "cancelTranscription", Qt::DirectConnection);
        const bool ended = waitFor([tool] { return !callBool(tool, "isBusy"); }, 20000);
        settle(500);
        check(ended && t.elapsed() < 20000 && QFileInfo::exists(wav2) && !callBool(tool, "isTranscribingRecording"),
              QStringLiteral("Cancel stops it long before the end of the recording; the recording stays"), QString::number(t.elapsed()));
        const QString textFile = wav2.left(wav2.size() - 4) + QStringLiteral(".txt");
        check(!QFileInfo::exists(textFile) || readAll(textFile).trimmed().size() < 400,
              QStringLiteral("... and keeps its Transcribe button (it can run again)"));
        qunsetenv("QBAI_FAKE_TRANSCRIBE_MS");
        writeWav(audio, 2);
    }

    // ================================================================ F4: the recording is read in the worker, Cancel does not wait for a loading model
    {
        writeWav(audio, 8);
        const QString wav3 = recordOnce();
        qputenv("QB_SPEECH_READ_MS", "1500");   // the file takes 1.5 s to read (a slow drive)
        QElapsedTimer t;
        t.start();
        bool started = false;
        QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav3));
        const qint64 startMs = t.elapsed();
        check(started && startMs < 700 && callBool(tool, "isBusy"),
              QStringLiteral("TRANSCRIPTION-6: starting a transcription does not wait for the file to be read"), QString::number(startMs));
        QMetaObject::invokeMethod(tool, "cancelTranscription", Qt::DirectConnection);
        check(!callBool(tool, "isBusy"), QStringLiteral("TRANSCRIPTION-12: Cancel while the file is read ends the run at once"));
        qunsetenv("QB_SPEECH_READ_MS");
        settle(1800);   // (the worker's late answer is dropped)
        check(!callBool(tool, "isBusy") && !callBool(tool, "isTranscribingRecording"), QStringLiteral("... and the late answer starts nothing"));
        qputenv("QB_SPEECH_LOAD_MS", "2500");   // the model takes 2.5 s to load
        t.restart();
        started = false;
        QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav3));
        settle(400);
        QMetaObject::invokeMethod(tool, "cancelTranscription", Qt::DirectConnection);
        const bool freed = !callBool(tool, "isBusy");
        check(started && freed && t.elapsed() < 1500,
              QStringLiteral("TRANSCRIPTION-12: Cancel while the model loads returns at once"), QString::number(t.elapsed()));
        qunsetenv("QB_SPEECH_LOAD_MS");
        // a new run right after: it must not be disturbed by the answers of the cancelled one
        settle(300);
        started = false;
        QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav3));
        const bool ended = waitFor([tool] { return !callBool(tool, "isBusy"); }, 30000);
        const QString text3 = wav3.left(wav3.size() - 4) + QStringLiteral(".txt");
        check(started && ended && QFileInfo::exists(text3), QStringLiteral("... and the next run after it completes with its text"));
        writeWav(audio, 2);
    }

    // ================================================================ STF4: the model file is read in the work thread; the timing lines
    {
        writeWav(audio, 6);
        const QString wav4 = recordOnce();
        const QString text4 = wav4.left(wav4.size() - 4) + QStringLiteral(".txt");
        // another device than the run before: the model is loaded again, so that the load's steps are timed
        toolhost::host().setSetting(QStringLiteral("speech-transcription"), QStringLiteral("device"), QStringLiteral("cpu"));
        qputenv("QB_SPEECH_HEADER_MS", "1500");   // the model file takes 1.5 s to answer (a slow network drive)
        // the program's and the add-on's timing lines of this run (QB_TIMING) into a file
        const QString timingFile = home.path() + QStringLiteral("/timing.txt");
        std::fflush(stderr);
        const int savedErr = ::dup(2);
        const int timingFd = ::open(timingFile.toLocal8Bit().constData(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (timingFd >= 0) {
            ::dup2(timingFd, 2);
            ::close(timingFd);
        }
        QElapsedTimer t;
        t.start();
        bool started = false;
        QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, started), Q_ARG(QString, wav4));
        const qint64 startMs = t.elapsed();
        check(started && startMs < 700 && callBool(tool, "isBusy"),
              QStringLiteral("STF4: starting a transcription does not wait for the model file (the work thread reads its header)"),
              QString::number(startMs));
        // the window's thread held up for 0.4 s while the work thread reads the header: the run's watch names it (QB_TIMING)
        settle(200);
        QThread::msleep(400);
        const bool ended = waitFor([tool] { return !callBool(tool, "isBusy"); }, 30000);
        settle(300);
        qunsetenv("QB_SPEECH_HEADER_MS");
        toolhost::host().setSetting(QStringLiteral("speech-transcription"), QStringLiteral("device"), QStringLiteral("auto"));
        check(started && ended && QFileInfo::exists(text4) && !readAll(text4).trimmed().isEmpty(),
              QStringLiteral("... the run reads the header in the work thread and completes with its text"), readAll(text4).left(200));
        std::fflush(stderr);
        if (savedErr >= 0) {
            ::dup2(savedErr, 2);
            ::close(savedErr);
        }
        const QString timing = readAll(timingFile);
        auto lineWith = [&timing](const QString &start) {
            for (const QString &l : timing.split(QLatin1Char('\n')))
                if (l.startsWith(start))
                    return l;
            return QString();
        };
        const QString startLine = lineWith(QStringLiteral("timing: speech transcribe start (window thread) "));
        const QString loadLine = lineWith(QStringLiteral("timing: speech model load (work thread) "));
        check(startLine.contains(QLatin1String("model check ")) && startLine.contains(QLatin1String("settings ")) && startLine.contains(QLatin1String("start "))
                  && startLine.contains(QLatin1String("list ")) && startLine.contains(QLatin1String("buttons ")),
              QStringLiteral("QB_TIMING: the start of a transcription prints the time of each step of the window's thread"), startLine);
        check(loadLine.contains(QLatin1String("engine library ")) && loadLine.contains(QLatin1String("devices ")) && loadLine.contains(QLatin1String("registry request "))
                  && loadLine.contains(QLatin1String(", load ")) && loadLine.contains(QLatin1String("registry loaded ")),
              QStringLiteral("... the model's load prints the time of each step of the work thread"), loadLine);
        // (STF4c: whichever registry calls this machine's load makes, and however many devices its engine lists: every registry line
        // names the window thread's share, and the device list read for the load names the work thread)
        QStringList registryLines, deviceLines;
        for (const QString &l : timing.split(QLatin1Char('\n'))) {
            if (l.startsWith(QLatin1String("timing: registry ")))
                registryLines << l;
            else if (l.startsWith(QLatin1String("timing: ai devices ")))
                deviceLines << l;
        }
        // a call: "registry <call> <n> ms: ..." (not the lines of the registry's own unloads and of a load's wait for them)
        const QRegularExpression call(QStringLiteral("^timing: registry (\\S+) \\d+ ms: (.*)$"));
        int calls = 0;
        bool sharesNamed = true, workThreadDevices = false;
        for (const QString &l : registryLines) {
            const QRegularExpressionMatch m = call.match(l);
            if (!m.hasMatch() || m.captured(1) == QLatin1String("unload"))
                continue;
            ++calls;
            sharesNamed = sharesNamed && QRegularExpression(QStringLiteral("window thread \\d+")).match(m.captured(2)).hasMatch();
        }
        sharesNamed = sharesNamed && calls > 0;
        for (const QString &l : deviceLines)
            workThreadDevices = workThreadDevices || (l.contains(QLatin1String("read anew")) && l.contains(QLatin1String("work thread")));
        check(sharesNamed && workThreadDevices,
              QStringLiteral("... each call of the model registry says how long the window thread worked on it; the device list says its thread"),
              registryLines.join(QStringLiteral(" | ")) + QStringLiteral(" || ") + deviceLines.join(QStringLiteral(" | ")));
        const QString late = lineWith(QStringLiteral("timing: speech window thread late "));
        const int lateMs = late.section(QLatin1Char(' '), 5, 5).toInt();
        check(lateMs >= 300 && late.contains(QLatin1String("work thread: reading the model's header")),
              QStringLiteral("... and the run's watch names a held-up window thread with what the work thread was doing then"), late);
        check(!lineWith(QStringLiteral("timing: speech run ")).isEmpty() && !lineWith(QStringLiteral("timing: speech model ready ")).isEmpty(),
              QStringLiteral("... and the run's end and the moment the model was ready"), lineWith(QStringLiteral("timing: speech run ")));
        writeWav(audio, 2);
    }

    // ================================================================ the add-on: its model replaces large-v3-turbo, and the way back
    {
        const QString standard = speechtest::installCatalogModel();
        check(callString(tool, "installedModelFile") == standard, QStringLiteral("the standard model is in use"), callString(tool, "installedModelFile"));
        QTemporaryDir content;
        qputenv("QB_TOOL_DATA", content.path().toUtf8());
        QDir().mkpath(content.path() + QStringLiteral("/transcription-model"));   // as the folder of the installed, enabled add-on
        qobject_cast<tools::ToolInterface *>(addon)->run(QStringLiteral("transcription-model.show"));
        settle(300);
        QWidget *win = modelWindow();
        check(win != nullptr, QStringLiteral("the add-on's window opens"));
        if (win) {
            // a bad file first: not a model, a wrong version, a model that crashes the process, one that does not load, one that hears nothing
            const QString dir = home.path();
            auto choose = [&](const QString &file) {
                QMetaObject::invokeMethod(win, "chooseFile", Qt::DirectConnection, Q_ARG(QString, file));
                waitFor([win] { return !callBool(win, "isChecking"); }, 120000);
                settle(200);
                return callString(win, "message");
            };
            QFile text(dir + QStringLiteral("/notes.bin"));
            text.open(QIODevice::WriteOnly);
            text.write(QByteArray("this is not a model file at all, only some text\n").repeated(10));
            text.close();
            QString m = choose(text.fileName());
            check(m.contains(QLatin1String("not used")) && callString(tool, "installedModelFile") == standard,
                  QStringLiteral("a file that is no model is refused, the standard model stays"), m);
            m = choose(writeModel(dir + QStringLiteral("/english.bin"), "OK", 51864));
            check(m.contains(QLatin1String("not used")) && callString(tool, "installedModelFile") == standard,
                  QStringLiteral("an English-only model is refused"), m);
            m = choose(writeModel(dir + QStringLiteral("/crash.bin"), "CRASH"));
            check(m.contains(QLatin1String("not used")) && callString(tool, "installedModelFile") == standard && tool && addon,
                  QStringLiteral("a model file that crashes the engine is refused, and the program is still running"), m);
            m = choose(writeModel(dir + QStringLiteral("/fail.bin"), "FAIL"));
            check(m.contains(QLatin1String("not used")) && callString(tool, "installedModelFile") == standard,
                  QStringLiteral("a model file that does not load is refused"), m);
            m = choose(writeModel(dir + QStringLiteral("/empty.bin"), "EMPTY"));
            check(m.contains(QLatin1String("not used")) && callString(tool, "installedModelFile") == standard,
                  QStringLiteral("a model that hears nothing in the test recording is refused"), m);
            // a good one
            const QString good = writeModel(dir + QStringLiteral("/mymodel.bin"), "GOOD");
            // TRANSCRIPTION-13: the program's memory rule decides before the check process starts: no memory, no check
            {
                qb::sysmem::Figures none;
                none.total = qint64(8) << 30;
                none.available = 0;
                qb::sysmem::setFakeRam(none);
                m = choose(good);
                qb::sysmem::clearFakeRam();
                check(!m.contains(QLatin1String("passed")) && m.contains(QLatin1String("not checked now")) && callString(tool, "installedModelFile") != good,
                      QStringLiteral("TRANSCRIPTION-13: with no memory free the check does not start (the memory rule)"), m);
            }
            m = choose(good);
            check(m.contains(QLatin1String("passed")) && callString(tool, "installedModelFile") == good,
                  QStringLiteral("a good model passes the test transcription and replaces large-v3-turbo"), m);
            const QString before = callString(win, "inUse");
            check(before.contains(QLatin1String("mymodel.bin")), QStringLiteral("... the window says which one is in use"), before);
            // it is used for the text
            const QString wav = recordOnce();
            bool again = false;
            QMetaObject::invokeMethod(tool, "transcribeRecording", Qt::DirectConnection, Q_RETURN_ARG(bool, again), Q_ARG(QString, wav));
            waitFor([tool] { return !callBool(tool, "isBusy"); }, 60000);
            settle(300);
            const QString textFile = wav.left(wav.size() - 4) + QStringLiteral(".txt");
            check(again && readAll(textFile).trimmed().split(QLatin1Char(' ')).size() >= 3,
                  QStringLiteral("... and it writes the text"), readAll(textFile));
            // the model file is gone or the add-on is switched off: the standard model applies again
            QDir(content.path() + QStringLiteral("/transcription-model")).removeRecursively();
            check(callString(tool, "installedModelFile") == standard && !callBool(tool, "modelMissing"),
                  QStringLiteral("the add-on removed or switched off: large-v3-turbo applies again"), callString(tool, "installedModelFile"));
            speechtest::removeCatalogModel();
            check(callString(tool, "installedModelFile").isEmpty() && callBool(tool, "modelMissing"),
                  QStringLiteral("... and it is downloaded when it is missing (Transcribe is struck through until then)"));
            QDir().mkpath(content.path() + QStringLiteral("/transcription-model"));
            check(callString(tool, "installedModelFile") == good && !callBool(tool, "modelMissing"),
                  QStringLiteral("the add-on back on: its model again, no download needed"), callString(tool, "installedModelFile"));
            QMetaObject::invokeMethod(win, "useStandardModel", Qt::DirectConnection);
            check(callString(tool, "installedModelFile").isEmpty(),
                  QStringLiteral("\"Use the standard model\" in the add-on's window drops its file"));
            win->close();
        }
    }

    delete wp;
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
