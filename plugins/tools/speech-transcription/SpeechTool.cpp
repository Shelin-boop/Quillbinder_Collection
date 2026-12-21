#include "SpeechTool.h"
#include "core/TestSwitches.h"
#include "core/Timing.h"
#include "ui/Ask.h"
#include "tools/QbAi.h"

#include "core/SafeSave.h"

#include <QActionGroup>
#if defined(Q_OS_ANDROID)
#include <QPermissions>
#endif
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QRegularExpression>
#include <QFileSystemWatcher>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <memory>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QSysInfo>
#include <QThread>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <memory>

using namespace qb::tools;

namespace {

// The engine and the Qt Multimedia of the add-on are loaded by their full path (Windows: W4a, 2026-11-11; the
// libraries they need are looked for beside them first, as MediaEngineWin.cpp does).
#ifdef Q_OS_WIN
const QString kImplFile = QStringLiteral("/qb-speech-impl.dll");
const QString kMultimediaFile = QStringLiteral("/Qt6Multimedia.dll");
void *openLibrary(const QString &path, bool /*global*/)
{
    return ::LoadLibraryExW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()), nullptr,
                            LOAD_WITH_ALTERED_SEARCH_PATH);
}
void *librarySymbol(void *h, const char *name)
{
    return reinterpret_cast<void *>(::GetProcAddress(static_cast<HMODULE>(h), name));
}
QString libraryError()
{
    const DWORD code = ::GetLastError();
    wchar_t *msg = nullptr;
    ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                     code, 0, reinterpret_cast<LPWSTR>(&msg), 0, nullptr);
    const QString text = msg ? QString::fromWCharArray(msg).trimmed() : QString();
    if (msg)
        ::LocalFree(msg);
    return QStringLiteral("%1 (%2)").arg(text).arg(code);
}
#else
const QString kImplFile = QStringLiteral("/libqb-speech-impl.so");
const QString kMultimediaFile = QStringLiteral("/lib/libQt6Multimedia.so.6");
void *openLibrary(const QString &path, bool global)
{
    return dlopen(QFile::encodeName(path).constData(), RTLD_NOW | (global ? RTLD_GLOBAL : RTLD_LOCAL));
}
void *librarySymbol(void *h, const char *name) { return dlsym(h, name); }
QString libraryError() { return QString::fromLocal8Bit(dlerror()); }
#endif

const QString kRecord = QStringLiteral("speech-transcription.record");
const QString kRecordOnly = QStringLiteral("speech-transcription.record-only");
const QString kShow = QStringLiteral("speech-transcription.show");
const QString kTab = QStringLiteral("speech-transcription.list");

QIcon themeIcon(const QString &name)
{
    return QIcon::fromTheme(name);
}

bool quiet() { return QB_TEST_ENV_SET("QB_NO_DIALOGS"); }

QString sizeText(qint64 bytes)
{
    if (bytes >= 1000LL * 1000 * 1000)
        return QObject::tr("%1 GB").arg(bytes / 1e9, 0, 'f', 1);
    return QObject::tr("%1 MB").arg(qRound64(bytes / 1e6));
}

} // namespace

// ==================================================================== the tool

QList<Command> SpeechTool::commands() const
{
    Command rec;
    rec.key = kRecord;
    rec.text = tr("&Speech Transcription");
    rec.place = QStringLiteral("edit/writing-tools");
    rec.icon = QStringLiteral("audio-input-microphone");
    rec.toolTip = tr("Start or stop a recording (the arrow beside the button: microphone and options)");
    // 0.99.0: the small interface's round button; since 1.11 it does what the main button does (every recording is only a recording)
    Command only;
    only.key = kRecordOnly;
    only.text = tr("Record &Only");
    only.place = QStringLiteral("edit/writing-tools");
    only.icon = QStringLiteral("media-record");
    only.toolTip = tr("Start or stop a recording without writing its text (the text can be written later with Transcribe)");
    Command show;
    show.key = kShow;
    show.text = tr("Show Transcri&ptions");
    show.place = QStringLiteral("edit/writing-tools");
    show.icon = QStringLiteral("view-list-text");
    show.toolTip = tr("The transcriptions in the inspector");
    return {rec, only, show};
}

void SpeechTool::setHost(ToolHost *host)
{
    m_host = host;
    migrateSettings();
}

// 0.100.0 (item 140): the settings of 1.10 and before. There is one model now (the catalog's), no live mode, no other address:
// the old keys are cleared once, so that a program that was updated from 0.99.0 starts with the one model and records only. The
// old model files stay where they are; the download window offers them for removal (core/AiModelInfo.h).
void SpeechTool::migrateSettings()
{
    // TRANSCRIPTION-8: a program older than 0.100.0 (interface below 1.4) has no catalog entry for the model: the settings of 1.10
    // stay as they are there, and nothing here works
    if (!m_host || !hostSupported() || setting(QStringLiteral("settingsVersion"), 0).toInt() >= 2)
        return;
    for (const char *old : {"mode", "writeIntoText", "source", "otherAddress", "modelFile"})
        setSetting(QString::fromLatin1(old), QVariant());
    setSetting(QStringLiteral("model"), QString::fromLatin1(kModelId));
    setSetting(QStringLiteral("settingsVersion"), 2);
}

QString SpeechTool::optionsPage() const
{
    // a section of its own needs the program's interface 1.1 (0.61)
    return m_host && m_host->apiVersion() >= 110 ? QStringLiteral("Section") : QStringLiteral("General");
}

bool SpeechTool::hostSupported() const
{
    return m_host && m_host->apiVersion() >= 140;
}

void SpeechTool::run(const QString &key)
{
    if (m_host && !hostSupported()) {
        m_host->showMessage(tr("Speech Transcription 1.11 needs Quillbinder 0.100.0 or later."), 8000);
        return;
    }
    if (key == kRecord)
        toggleRecording();
    else if (key == kRecordOnly) {
        if (isRecording())
            stopRecording();
        else if (!isBusy())
            startRecordOnly(QString());
        else
            refuseRecording();
    } else if (key == kShow && m_host && m_host->apiVersion() >= 110)
        m_host->showInspectorTab(kTab);
}

void SpeechTool::shutdown()
{
    // the program ends while a recording runs: stop it and let the pieces still waiting be written
    // (at most a minute), so nothing that was said gets lost
    if (!m_transcribingWav.isEmpty()) {
        m_transcribeStopped = true; // the recording keeps its Transcribe button
        m_queue.clear();
        if (m_engine)
            m_engine->cancel();     // TRANSCRIPTION-12: the model's call is stopped, not waited for
    } else if (m_engine && m_engine->isRecording()) {
        m_engine->stop();
    }
    QElapsedTimer t;
    t.start();
    while (m_engine && m_engine->isBusy() && t.elapsed() < 60000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(20);
    }
    if (m_panel)
        m_panel->saveOrKeep(); // 0.65.0: at the end, an emergency copy when it cannot be saved
}

QList<InspectorTab> SpeechTool::inspectorTabs() const
{
    return {InspectorTab{kTab, QStringLiteral("audio-input-microphone"), tr("Speech transcriptions")}};
}

QWidget *SpeechTool::createInspectorTab(const QString &key, QWidget *parent)
{
    if (key != kTab)
        return nullptr;
    auto *p = new TranscriptPanel(this, parent);
    m_panel = p;
    return p;
}

QList<ToolbarButton> SpeechTool::toolbarButtons() const
{
    // on the right of the main toolbar, before the inspector's button (it opens the inspector)
    return {ToolbarButton{kRecord, QStringLiteral("showInspector")}};
}

QMenu *SpeechTool::commandMenu(const QString &commandKey)
{
    if (commandKey != kRecord)
        return nullptr;
    if (!m_menu) {
        m_menu = new QMenu;
        m_menu->setObjectName(QStringLiteral("speechMenu"));
        connect(m_menu, &QMenu::aboutToShow, this, &SpeechTool::fillMenu);
        fillMenu();
    }
    return m_menu;
}

void SpeechTool::fillMenu()
{
    m_menu->clear();
    QAction *head = m_menu->addAction(tr("Microphone"));
    head->setEnabled(false);
    QString error;
    speech::EngineInterface *e = engine(&error);
    const QByteArray chosen = setting(QStringLiteral("audioInput")).toByteArray();
    auto *group = new QActionGroup(m_menu);
    QAction *def = m_menu->addAction(tr("The System's Default Input"));
    def->setCheckable(true);
    def->setChecked(chosen.isEmpty());
    group->addAction(def);
    connect(def, &QAction::triggered, this, [this] { setSetting(QStringLiteral("audioInput"), QByteArray()); });
    if (e) {
        for (const speech::AudioInput &in : e->audioInputs()) {
            QAction *ac = m_menu->addAction(in.isDefault ? tr("%1 (default)").arg(in.name) : in.name);
            ac->setCheckable(true);
            ac->setChecked(in.id == chosen);
            group->addAction(ac);
            const QByteArray id = in.id;
            connect(ac, &QAction::triggered, this, [this, id] { setSetting(QStringLiteral("audioInput"), id); });
        }
    } else {
        m_menu->addAction(error)->setEnabled(false);
    }
    m_menu->addSeparator();
    connect(m_menu->addAction(themeIcon(QStringLiteral("view-list-text")), tr("Show Transcriptions")), &QAction::triggered,
            this, [this] { run(kShow); });
    QAction *opt = m_menu->addAction(themeIcon(QStringLiteral("configure")), tr("Speech Transcription Options…"));
    opt->setObjectName(QStringLiteral("speechOptions"));
    connect(opt, &QAction::triggered, this, [this] {
        if (m_host && m_host->apiVersion() >= 110)
            m_host->showOptions(id());
    });
}

QVariant SpeechTool::setting(const QString &key, const QVariant &def) const
{
    return m_host ? m_host->setting(id(), key, def) : def;
}

void SpeechTool::setSetting(const QString &key, const QVariant &value)
{
    if (m_host)
        m_host->setSetting(id(), key, value);
}

QString SpeechTool::folder() const
{
    const QString f = setting(QStringLiteral("folder")).toString();
    return f.isEmpty() ? speech::defaultFolder() : f;
}

// 1.10: the model of the program's catalog (kModelId, installed with the program's download window) is used when no add-on
// provides one
QString SpeechTool::catalogModelFile() const
{
    if (!m_host || m_host->apiVersion() < 130)
        return QString();
    return m_host->aiModelFile(QString::fromLatin1(kModelId), QStringLiteral("model"));
}

// 0.100.0: the add-on "Transcription Model" keeps the model file the writer chose and checked in its own settings
// (file, size, checked); it counts only while that add-on is installed and switched on (it then has a folder of its own in
// the content the program hands out), and the file is there with the size that was checked
QString SpeechTool::providedModelFile() const
{
    if (!m_host || m_host->contentDirs(QString::fromLatin1(kProviderId)).isEmpty())
        return QString();
    const QString provider = QString::fromLatin1(kProviderId);
    if (!m_host->setting(provider, QStringLiteral("checked"), false).toBool())
        return QString();
    const QString file = m_host->setting(provider, QStringLiteral("file")).toString();
    const QFileInfo fi(file);
    // TRANSCRIPTION-10: the file that was checked, not another of the same size: size and modification time must both be unchanged
    if (file.isEmpty() || !fi.isFile() || fi.size() != m_host->setting(provider, QStringLiteral("size"), 0).toLongLong()
        || fi.lastModified().toMSecsSinceEpoch() != m_host->setting(provider, QStringLiteral("mtime"), 0).toLongLong())
        return QString();
    return file;
}

SpeechTool::ModelProbe SpeechTool::probeModel() const
{
    ModelProbe p;
    if (m_host && !m_host->contentDirs(QString::fromLatin1(kProviderId)).isEmpty()) {
        const QString provider = QString::fromLatin1(kProviderId);
        if (m_host->setting(provider, QStringLiteral("checked"), false).toBool()) {
            p.file = m_host->setting(provider, QStringLiteral("file")).toString();
            p.size = m_host->setting(provider, QStringLiteral("size"), 0).toLongLong();
            p.mtime = m_host->setting(provider, QStringLiteral("mtime"), 0).toLongLong();
            p.provided = !p.file.isEmpty();
        }
    }
    p.catalog = catalogModelFile();
    return p;
}

// as providedModelFile() / installedModelFile(), on what probeModel() gathered (this one touches the file)
bool SpeechTool::probeMissing(const ModelProbe &p)
{
    if (p.provided) {
        const QFileInfo fi(p.file);
        if (fi.isFile() && fi.size() == p.size && fi.lastModified().toMSecsSinceEpoch() == p.mtime)
            return false;
    }
    return p.catalog.isEmpty();
}

QString SpeechTool::installedModelFile() const
{
    const QString f = providedModelFile();
    return f.isEmpty() ? catalogModelFile() : f;
}

QString SpeechTool::installedModelId() const
{
    if (!providedModelFile().isEmpty())
        return QStringLiteral("file");
    return catalogModelFile().isEmpty() ? QString() : QString::fromLatin1(kModelId);
}

void SpeechTool::showModelWindow()
{
    if (!m_host)
        return;
    if (m_host->apiVersion() >= 140)
        m_host->showAiModels({QStringLiteral("asr")}, QString::fromLatin1(kModelId));
    else if (m_host->apiVersion() >= 110)
        m_host->showOptions(id());   // an older program: the options hold the model
}

QString SpeechTool::speechDir() const
{
    const QString env = qEnvironmentVariable("QB_SPEECH_DIR");
    if (!env.isEmpty())
        return env;
    const QStringList dirs = m_host ? m_host->contentDirs(QStringLiteral("speech")) : QStringList();
    return dirs.value(0);
}

QString SpeechTool::samplePath() const
{
    const QString env = QB_TEST_ENV("QB_SPEECH_SAMPLE");
    return env.isEmpty() ? speechDir() + QStringLiteral("/samples/jfk.wav") : env;
}

speech::EngineSettings SpeechTool::engineSettings() const
{
    speech::EngineSettings s;
    s.modelFile = installedModelFile();
    s.modelId = installedModelId().isEmpty() ? QStringLiteral("file") : installedModelId();
    // 0.100.0 (STF4): whether the model can translate is read from its file by the engine's work thread (Worker::prepare), not
    // here: this runs in the window's thread, and the model file may be slow to answer (TRANSCRIPTION-14)
    s.device = setting(QStringLiteral("device"), QStringLiteral("auto")).toString();   // 1.10: "auto", "cpu", "gpu:<name>"
    s.mainLanguage = setting(QStringLiteral("main"), QStringLiteral("en")).toString();
    s.fallbackLanguage = setting(QStringLiteral("fallback"), QStringLiteral("de")).toString();
    // 0.108.0: English and German only; a language stored by an older version becomes English (the text) or none (also spoken)
    if (s.mainLanguage != QLatin1String("en") && s.mainLanguage != QLatin1String("de"))
        s.mainLanguage = QStringLiteral("en");
    if (!s.fallbackLanguage.isEmpty() && s.fallbackLanguage != QLatin1String("en") && s.fallbackLanguage != QLatin1String("de"))
        s.fallbackLanguage.clear();
    s.keepOriginal = setting(QStringLiteral("keepOriginal"), false).toBool();
    s.careful = setting(QStringLiteral("careful"), false).toBool();
    s.hint = setting(QStringLiteral("hint")).toString();
    s.useContext = setting(QStringLiteral("useContext"), false).toBool();
    s.silenceGuard = setting(QStringLiteral("silenceGuard"), true).toBool();
    s.sensitivity = qBound(0, setting(QStringLiteral("sensitivity"), 1).toInt(), 2);
    s.pauseMs = qBound(300, setting(QStringLiteral("pauseMs"), 700).toInt(), 3000);
    s.paragraphMs = qBound(0, setting(QStringLiteral("paragraphMs"), 3000).toInt(), 30000);
    s.audioInput = setting(QStringLiteral("audioInput")).toByteArray();
    return s;
}

// ToolModels (1.3): the program's rule (idle too long, memory short) asks to unload the model; it never waits for a job
bool SpeechTool::unloadModel(const QString &id)
{
    return m_engine ? m_engine->unloadModelOfId(id) : true;
}

speech::EngineInterface *SpeechTool::engine(QString *error)
{
    if (m_engine)
        return m_engine;
    auto fail = [&](const QString &e) -> speech::EngineInterface * {
        m_engineError = e;
        if (error)
            *error = e;
        return nullptr;
    };
    if (!m_engineError.isEmpty())
        return fail(m_engineError);
    if (!m_host || m_host->apiVersion() < 130)
        return fail(tr("This version of the add-on needs Quillbinder 0.99.0 or later."));
    const QString dir = speechDir();
    const QString impl = dir + kImplFile;
    if (dir.isEmpty() || !QFileInfo::exists(impl))
        return fail(tr("The add-on's speech engine is missing (install the add-on again)."));
    // Qt Multimedia comes with the add-on (the program has none): loaded by its full path first,
    // so the engine takes this copy (the same Qt as the program) whatever the system has
    const QString mm = dir + kMultimediaFile;
    if (QFileInfo::exists(mm) && !openLibrary(mm, true))
        return fail(tr("Cannot load Qt Multimedia: %1").arg(libraryError()));
    if (QFileInfo::exists(dir + QStringLiteral("/qtplugins")))
        QCoreApplication::addLibraryPath(dir + QStringLiteral("/qtplugins"));
    void *h = openLibrary(impl, false);
    if (!h)
        return fail(tr("Cannot load the speech engine: %1").arg(libraryError()));
    auto create = reinterpret_cast<SpeechCreateFn>(librarySymbol(h, "qb_speech_impl_create"));
    if (!create)
        return fail(tr("The speech engine is damaged (no entry point)."));
    m_engine = create();
    m_engine->setHost(m_host);
    m_engine->onText = [this](const QString &t, bool p) { onText(t, p); };
    m_engine->onState = [this](const QString &s) { onState(s); };
    m_engine->onLevel = [this](float l) {
        if (m_panel)
            m_panel->setLevel(l);
    };
    m_engine->onError = [this](const QString &m) {
        m_lastError = m;
        if (!m_transcribingWav.isEmpty() && !m_runFailed) {
            m_runFailed = true;   // TRANSCRIPTION-3: the text is not complete (the first reason is kept)
            m_runError = m;
        }
        if (m_panel)
            m_panel->setState(QStringLiteral("error ") + m);
        // a recording that ended on a fault (full disk, microphone gone): the writer must see it
        if (m_transcribingWav.isEmpty() && !quiet())
            QTimer::singleShot(0, this, [this, m] {
                QMessageBox::warning(m_host ? m_host->window() : nullptr, tr("Speech Transcription"), m);
            });
    };
    return m_engine;
}

// ------------------------------------------------------------------ recording

bool SpeechTool::isBusy() const { return m_engine && m_engine->isBusy(); }
// a recording read for its text (0.64) is not "recording" for the button and the menu
bool SpeechTool::isRecording() const { return m_engine && m_engine->isRecording() && m_transcribingWav.isEmpty(); }

void SpeechTool::toggleRecording()
{
    if (isRecording())
        stopRecording();
    else if (!isBusy())
        startRecording();
    else
        refuseRecording();
}

// TRANSCRIPTION-4: the engine works on one thing at a time; a recording cannot start while a text is being written. Said, not
// swallowed: the status line, the message line of the window and a note; the buttons are put back.
bool SpeechTool::refuseRecording()
{
    m_lastError = tr("A transcription is running. Cancel it to record, or wait until it is finished.");
    if (m_panel)
        m_panel->setState(QStringLiteral("error ") + m_lastError);
    if (m_host && m_host->apiVersion() >= 110)
        m_host->showMessage(m_lastError, 8000);
    if (!quiet())
        QMessageBox::information(m_host ? m_host->window() : nullptr, tr("Speech Transcription"), m_lastError);
    updateCommand();   // the buttons show "not recording" again
    return false;
}

bool SpeechTool::startRecording(const QString &wavFile)
{
    m_lastError.clear();
    return startRecordOnly(wavFile);
}

// A recording (since 1.11 the only way): the microphone into "<date time>.wav" in the transcription folder; no model
// is needed or loaded. The list shows the recording with a Transcribe button.
bool SpeechTool::startRecordOnly(const QString &wavFile)
{
    QWidget *parent = m_host ? m_host->window() : nullptr;
#if defined(Q_OS_ANDROID) && QT_CONFIG(permissions)
    // Android 0.100.0 (item 119): the microphone needs the writer's permission, asked once by Android's own question at the
    // first recording; the recording starts when it is given
    const QMicrophonePermission microphone;
    switch (qApp->checkPermission(microphone)) {
    case Qt::PermissionStatus::Granted:
        break;
    case Qt::PermissionStatus::Undetermined:
        qApp->requestPermission(microphone, this, [this, wavFile](const QPermission &p) {
            if (p.status() == Qt::PermissionStatus::Granted)
                startRecordOnly(wavFile);
            else
                updateCommand();
        });
        return false;
    case Qt::PermissionStatus::Denied:
        m_lastError = tr("Quillbinder may not use the microphone. Allow it in Android's settings: Apps, Quillbinder, Permissions.");
        if (m_host && m_host->apiVersion() >= 110)
            m_host->showMessage(m_lastError, 8000);
        if (!quiet())
            QMessageBox::information(parent, tr("Speech Transcription"), m_lastError);
        updateCommand();
        return false;
    }
#endif
    QString error;
    speech::EngineInterface *e = engine(&error);
    if (!e) {
        m_lastError = error;
        if (!quiet())
            QMessageBox::warning(parent, tr("Speech Transcription"), error);
        return false;
    }
    const QString base = speech::newRecordingBase(folder(), QDateTime::currentDateTime());
    speech::EngineSettings s = engineSettings();
    s.recordOnly = true;
    s.recordFile = base + QStringLiteral(".wav");
    m_recFile = base + QStringLiteral(".txt"); // where its text goes later (the list selects it by name)
    m_tail.clear();
    if (!e->start(s, &error, wavFile)) {
        m_recFile.clear();
        m_lastError = error;
        if (!quiet())
            QMessageBox::warning(parent, tr("Speech Transcription"), error);
        return false;
    }
    if (m_host && m_host->apiVersion() >= 110)
        m_host->showInspectorTab(kTab);
    if (m_panel)
        m_panel->recordingStarted(m_recFile);
    updateCommand();
    emit recordingChanged(true);
    return true;
}

// "Transcribe" in a recording's line (0.64): the recording is read as fast as the model takes
// it; the text goes into "<name>.txt.part" and becomes "<name>.txt" when the whole recording is
// done (stopped before: the recording stays without text and can run again).
bool SpeechTool::transcribeRecording(const QString &wav)
{
    m_lastError.clear();
    QWidget *parent = m_host ? m_host->window() : nullptr;
    if (isBusy()) {
        if (!m_queue.contains(wav) && wav != m_transcribingWav)
            m_queue << wav; // after the one that runs
        return true;
    }
    // 0.100.0 (STF4): with QB_TIMING, the time of each step of the window's thread (the model is loaded by the work thread: its
    // steps are the line "speech model load")
    qb::timing::Laps laps;
    if (installedModelFile().isEmpty()) {
        // 0.100.0: Transcribe is struck through without the model; a click opens the download window
        m_queue.clear();
        m_lastError = tr("No speech model is installed yet.");
        showModelWindow();
        return false;
    }
    laps.lap("model check");
    QString error;
    speech::EngineInterface *e = engine(&error);
    if (!e || !QFileInfo::exists(wav)) {
        m_lastError = e ? tr("The recording is no longer there.") : error;
        return false;
    }
    laps.lap("engine");
    const QString text = QFileInfo(wav).absolutePath() + QLatin1Char('/') + QFileInfo(wav).completeBaseName() + QStringLiteral(".txt");
    m_recFile = speech::partFileFor(text);
    QFile::remove(m_recFile);
    QFile f(m_recFile);
    if (!f.open(QIODevice::WriteOnly)) {
        m_lastError = tr("The transcription file cannot be written: %1").arg(f.errorString());
        m_recFile.clear();
        return false;
    }
    f.close();
    m_tail.clear();
    laps.lap("text file");
    speech::EngineSettings s = engineSettings();
    s.fileAsFast = true;
    laps.lap("settings");
    m_transcribingWav = wav;
    m_transcribeStopped = false;
    m_runFailed = false;
    m_runError.clear();
    if (!e->start(s, &error, wav)) {
        QFile::remove(m_recFile);
        m_recFile.clear();
        m_transcribingWav.clear();
        m_lastError = error;
        if (!quiet())
            QMessageBox::warning(parent, tr("Speech Transcription"), error);
        return false;
    }
    laps.lap("start");
    if (m_panel)
        m_panel->transcriptionStarted(text);
    laps.lap("list");
    updateCommand();
    laps.lap("buttons");
    laps.print("speech transcribe start (window thread)");
    return true;
}

int SpeechTool::transcribeAll()
{
    QStringList waiting;
    const QList<speech::Transcript> all = speech::transcriptsIn(folder());
    for (auto it = all.crbegin(); it != all.crend(); ++it) // the oldest first
        if (it->pending() && it->audio != m_transcribingWav)
            waiting << it->audio;
    if (waiting.isEmpty())
        return 0;
    for (const QString &w : waiting.mid(1))
        if (!m_queue.contains(w))
            m_queue << w;
    transcribeRecording(waiting.first());
    return int(waiting.size());
}

bool SpeechTool::isTranscribingRecording() const { return !m_transcribingWav.isEmpty(); }

// Cancel in the panel: the rest of the recording is not read, the ones waiting are dropped, the recording keeps its Transcribe button
void SpeechTool::cancelTranscription()
{
    if (!m_transcribingWav.isEmpty())
        stopRecording();
    else
        m_queue.clear();
}

void SpeechTool::stopRecording()
{
    if (!m_transcribingWav.isEmpty()) {
        m_transcribeStopped = true; // the rest of the recording is not read: it stays without text
        m_queue.clear();
        if (m_engine)
            m_engine->cancel();    // TRANSCRIPTION-12: no flush of the buffer, the model's call is stopped
    } else if (m_engine) {
        m_engine->stop();
    }
    updateCommand();
}

// the recording was read to its end: its text is complete (only when nothing failed on the way)
void SpeechTool::finishRecordingText()
{
    const QString wav = m_transcribingWav;
    const QString part = m_recFile;
    const bool failed = m_runFailed;
    const QString why = m_runError;
    m_transcribingWav.clear();
    m_recFile.clear();
    m_runFailed = false;
    m_runError.clear();
    const QString text = part.left(part.size() - 5); // without ".part"
    const QString name = QFileInfo(wav).completeBaseName();
    QString notice;
    if (m_transcribeStopped) {
        QFile::remove(part);
    } else if (failed) {
        // TRANSCRIPTION-3: like Cancel: no text that looks complete, the recording stays and keeps its Transcribe button; the
        // recordings still waiting are not started (they would meet the same fault)
        QFile::remove(part);
        m_queue.clear();
        notice = tr("The text of \"%1\" could not be written: %2 The recording is kept and can be transcribed again.").arg(name, why);
    } else {
        QFile::remove(text);
        if (!QFile::rename(part, text)) {
            QFile::remove(part);
            notice = tr("The text of \"%1\" could not be saved. The recording is kept.").arg(name);
        } else if (setting(QStringLiteral("deleteRecording"), false).toBool()) {
            // only after a run without a fault and with a text; never for good when the trash fails
            if (QFileInfo(text).size() <= 0)
                notice = tr("The recording \"%1\" was kept: no text was found in it.").arg(name);
            else if (QFileInfo::exists(wav) && !QFile::moveToTrash(wav))
                notice = tr("The recording \"%1\" was kept: the trash cannot take it on this drive.").arg(name);
        }
    }
    m_transcribeStopped = false;
    if (m_panel)
        m_panel->transcriptionFinished(text);
    if (!notice.isEmpty()) {
        m_lastError = notice;
        if (m_panel)
            m_panel->setState(QStringLiteral("error ") + notice);
        if (failed && !quiet())
            QTimer::singleShot(0, this, [this, notice] {
                QMessageBox::warning(m_host ? m_host->window() : nullptr, tr("Speech Transcription"), notice);
            });
    }
    if (!m_queue.isEmpty())
        QTimer::singleShot(0, this, [this] { startNextQueued(); });
}

// TRANSCRIPTION-15: the next recording that can start; one that cannot (gone, renamed, the folder not writable) is skipped
// and named, the others go on
void SpeechTool::startNextQueued()
{
    QStringList skipped;
    while (!m_queue.isEmpty() && !isBusy()) {
        const QString wav = m_queue.takeFirst();
        if (transcribeRecording(wav))
            break;
        skipped << QFileInfo(wav).completeBaseName();
    }
    if (!skipped.isEmpty() && m_panel) {
        const QString note = tr("Not started: %1 (%2)").arg(skipped.join(QStringLiteral(", ")), m_lastError);
        m_panel->setState(QStringLiteral("error ") + note);
        m_panel->refresh();
    }
}

void SpeechTool::onText(const QString &text, bool newParagraph)
{
    const QString add = speech::joinPiece(m_tail, text, newParagraph);
    if (add.isEmpty() || m_recFile.isEmpty())
        return;
    // written at once: what was said is safe even if the program ends
    QFile f(m_recFile);
    const QByteArray bytes = add.toUtf8();
    if (!f.open(QIODevice::Append) || f.write(bytes) != bytes.size() || !f.flush()) {
        // TRANSCRIPTION-5: pieces that cannot be written make the run incomplete (it is then not kept as the text)
        if (!m_runFailed) {
            m_runFailed = true;
            m_runError = tr("The text file cannot be written: %1").arg(f.errorString());
        }
    }
    f.close();
    m_tail = (m_tail + add).right(8);
    if (m_panel)
        m_panel->appendPiece(add);
}

void SpeechTool::onState(const QString &state)
{
    if (m_panel)
        m_panel->setState(state);
    if (state == QLatin1String("finished")) {
        if (!m_transcribingWav.isEmpty())
            finishRecordingText();
        else if (!m_queue.isEmpty()) // recordings that waited for a live recording to end
            QTimer::singleShot(0, this, [this] {
                if (!m_queue.isEmpty() && !isBusy())
                    startNextQueued();
            });
        updateCommand();
        emit recordingChanged(false);
    }
}

void SpeechTool::updateCommand()
{
    if (!m_host || m_host->apiVersion() < 110)
        return;
    const bool on = isRecording();
    m_host->setCommandState(kRecord, on, on ? QStringLiteral("media-record") : QString(),
                            on ? tr("Stop speech transcription") : QString());
    if (m_panel)
        m_panel->setRecording(on);
}

// ==================================================================== the inspector tab

TranscriptPanel::TranscriptPanel(SpeechTool *tool, QWidget *parent) : QWidget(parent), m_tool(tool)
{
    setObjectName(QStringLiteral("speechPanel"));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(4, 4, 4, 4);
    auto *bar = new QHBoxLayout;
    auto button = [this, bar](const QString &icon, const QString &tip, const char *name) {
        auto *b = new QToolButton(this);
        b->setIcon(QIcon::fromTheme(icon));
        b->setToolTip(tip);
        b->setAutoRaise(true);
        b->setObjectName(QLatin1String(name));
        bar->addWidget(b);
        return b;
    };
    m_record = button(QStringLiteral("audio-input-microphone"), tr("Start or stop speech transcription"), "speechRecord");
    m_record->setCheckable(true);
    m_rename = button(QStringLiteral("edit-rename"), tr("Rename the transcription"), "speechRename");
    m_copy = button(QStringLiteral("edit-copy"), tr("Copy the whole text"), "speechCopy");
    m_insert = button(QStringLiteral("insert-text"), tr("Put the marked part of the text (all of it when nothing is marked) into the text you are editing, at the cursor"),
                      "speechInsert");
    m_insert->setText(tr("Insert at Cursor"));
    m_insert->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_delete = button(QStringLiteral("edit-delete"), tr("Move the transcription to the trash"), "speechDelete");
    m_transcribeAll = button(QStringLiteral("document-edit"), tr("Write the text of every recording that has none yet"),
                             "speechTranscribeAll");
    m_transcribeAll->setText(tr("Transcribe All"));
    m_transcribeAll->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addStretch(1);
    m_folderButton = button(QStringLiteral("folder-open"), tr("Show the folder of the transcriptions"), "speechFolder");
    lay->addLayout(bar);
    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("speechList"));
    m_list->setMaximumHeight(150);
    lay->addWidget(m_list);
    m_edit = new QPlainTextEdit(this);
    m_edit->setObjectName(QStringLiteral("speechText"));
    m_edit->setPlaceholderText(tr("Choose a transcription, or press the microphone to start one."));
    lay->addWidget(m_edit, 1);
    m_level = new QProgressBar(this);
    m_level->setObjectName(QStringLiteral("speechLevel"));
    m_level->setRange(0, 100);
    m_level->setTextVisible(false);
    m_level->setMaximumHeight(6);
    m_level->hide();
    lay->addWidget(m_level);
    // 0.100.0: the progress of a recording's text and the way to stop it
    auto *transRow = new QHBoxLayout;
    m_transProgress = new QProgressBar(this);
    m_transProgress->setObjectName(QStringLiteral("speechTranscribeProgress"));
    m_transProgress->setRange(0, 100);
    m_transProgress->setFormat(tr("Writing the text: %p %"));
    m_transCancel = new QPushButton(tr("Cancel"), this);
    m_transCancel->setObjectName(QStringLiteral("speechTranscribeCancel"));
    m_transCancel->setToolTip(tr("Stop writing the text; the recording keeps its Transcribe button"));
    transRow->addWidget(m_transProgress, 1);
    transRow->addWidget(m_transCancel);
    lay->addLayout(transRow);
    m_transProgress->hide();
    m_transCancel->hide();
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("speechStatus"));
    m_status->setWordWrap(true);
    lay->addWidget(m_status);

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(800);
    connect(m_saveTimer, &QTimer::timeout, this, &TranscriptPanel::save);
    m_watch = new QFileSystemWatcher(this);
    connect(m_watch, &QFileSystemWatcher::directoryChanged, this, [this] { QTimer::singleShot(200, this, &TranscriptPanel::refresh); });

    connect(m_record, &QToolButton::clicked, m_tool, &SpeechTool::toggleRecording);
    connect(m_rename, &QToolButton::clicked, this, [this] {
        bool ok = false;
        const QString t = QInputDialog::getText(this, tr("Rename"), tr("Name:"), QLineEdit::Normal,
                                                QFileInfo(m_file).completeBaseName(), &ok);
        if (ok && !t.trimmed().isEmpty())
            rename(t.trimmed());
    });
    connect(m_copy, &QToolButton::clicked, this, &TranscriptPanel::copyAll);
    connect(m_insert, &QToolButton::clicked, this, [this] { insertAtCursor(); });
    connect(m_edit, &QPlainTextEdit::selectionChanged, this, &TranscriptPanel::updateButtons);
    connect(m_edit, &QPlainTextEdit::textChanged, this, &TranscriptPanel::updateButtons);
    connect(m_transcribeAll, &QToolButton::clicked, m_tool, [this] { m_tool->transcribeAll(); updateButtons(); });
    connect(m_delete, &QToolButton::clicked, this, [this] { remove(true); });
    connect(m_folderButton, &QToolButton::clicked, this, [this] {
        QDir().mkpath(m_tool->folder());
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_tool->folder()));
    });
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_loading || row < 0)
            return;
        if (!save()) {
            // 0.65.0: a text that could not be saved stays open (switching would throw it away)
            m_loading = true;
            for (int i = 0; i < m_list->count(); ++i)
                if (m_list->item(i)->data(Qt::UserRole).toString() == m_file)
                    m_list->setCurrentRow(i);
            m_loading = false;
            QApplication::beep();
            return;
        }
        load(m_list->item(row)->data(Qt::UserRole).toString());
    });
    connect(m_edit, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_loading && !m_file.isEmpty() && m_file != m_recordingFile)
            m_saveTimer->start();
    });
    connect(m_tool, &SpeechTool::recordingChanged, this, &TranscriptPanel::setRecording);
    connect(m_transCancel, &QPushButton::clicked, m_tool, &SpeechTool::cancelTranscription);
    // the model comes with the program's download window or goes with the add-on "Transcription Model": Transcribe is struck
    // through while there is none (the plugin has no signal of those, so the state is looked at now and then)
    m_modelTimer = new QTimer(this);
    m_modelTimer->setInterval(1000);   // (the look is made in a thread of its own: cheap)
    connect(m_modelTimer, &QTimer::timeout, this, &TranscriptPanel::refreshModelState);
    m_modelTimer->start();
    // TRANSCRIPTION-14: the first look is made in a thread too (until it answers, the model counts as there); the file is
    // never asked in the window's thread
    m_forceModelCheck = true;
    refreshModelState();
    m_forceModelCheck = false;
    refresh();
    setState(QString());
}

TranscriptPanel::~TranscriptPanel()
{
    saveOrKeep();
}

void TranscriptPanel::refresh()
{
    const QString folder = m_tool->folder();
    if (!m_tool->isBusy())
        speech::removeLeftoverParts(folder); // 0.93.0: what a cut-off transcription left (an hour old)
    if (folder != m_folder) {
        if (!m_watch->directories().isEmpty())
            m_watch->removePaths(m_watch->directories());
        m_folder = folder;
        if (QFileInfo::exists(folder))
            m_watch->addPath(folder);
    }
    m_loading = true;
    m_list->clear();
    int row = -1;
    m_pending = 0;
    for (const speech::Transcript &t : speech::transcriptsIn(folder)) {
        auto *it = new QListWidgetItem(t.title, m_list);
        it->setData(Qt::UserRole, t.file);
        it->setData(Qt::UserRole + 1, t.audio);
        if (!t.audio.isEmpty())
            it->setIcon(QIcon::fromTheme(QStringLiteral("audio-x-generic")));
        if (t.pending() && t.file != m_recordingFile) {
            // 0.64: a recording without text yet: its Transcribe button in the line
            ++m_pending;
            it->setToolTip(tr("A recording without text yet (%1). Transcribe writes its text now.")
                               .arg(sizeText(QFileInfo(t.audio).size())));
            auto *w = new QWidget(m_list);
            auto *h = new QHBoxLayout(w);
            h->setContentsMargins(0, 0, 4, 0);
            h->addStretch(1);
            auto *b = new QToolButton(w);
            b->setText(m_tool->isTranscribingRecording() && m_tool->queuedRecordings().contains(t.audio) ? tr("Waiting")
                                                                                                        : tr("Transcribe"));
            b->setObjectName(QStringLiteral("speechTranscribeNow"));
            b->setToolTip(tr("Write the text of this recording now"));
            b->setAutoRaise(true);
            b->setEnabled(!m_tool->queuedRecordings().contains(t.audio));
            const QString wav = t.audio;
            if (m_modelMissing) {
                QFont f = b->font();
                f.setStrikeOut(true);   // 0.100.0: no model yet; a click opens the download window
                b->setFont(f);
                b->setToolTip(tr("The speech model is not downloaded yet. Click to open the download window."));
            }
            connect(b, &QToolButton::clicked, m_tool, [this, wav, b] {
                if (m_tool->modelMissing()) {
                    m_tool->showModelWindow();
                    return;
                }
                b->setText(tr("Waiting"));
                b->setEnabled(false);
                m_tool->transcribeRecording(wav);
            });
            h->addWidget(b);
            it->setSizeHint(QSize(it->sizeHint().width(), qMax(w->sizeHint().height(), m_list->fontMetrics().height() + 8)));
            m_list->setItemWidget(it, w);
        }
        if (t.file == m_file)
            row = m_list->count() - 1;
    }
    m_list->setCurrentRow(row);
    m_loading = false;
    if (row < 0 && !m_file.isEmpty() && !QFileInfo::exists(m_file)) {
        m_file.clear();
        m_loading = true;
        m_edit->clear();
        m_loading = false;
    }
    updateButtons();
}

void TranscriptPanel::load(const QString &file)
{
    m_loading = true;
    m_file = file;
    QFile f(file);
    const bool exists = f.open(QIODevice::ReadOnly);
    m_edit->setPlainText(exists ? QString::fromUtf8(f.readAll()) : QString());
    // a recording without text yet (0.64): nothing to edit until Transcribe has written it
    m_edit->setReadOnly((file == m_recordingFile && m_tool->isBusy()) || !exists);
    m_edit->setPlaceholderText(exists || file.isEmpty() ? tr("Choose a transcription, or press the microphone to start one.")
                                                        : tr("This recording has no text yet. Press Transcribe in its line "
                                                             "(or Transcribe All) to write it."));
    m_loading = false;
    updateButtons();
}

bool TranscriptPanel::selectTranscript(const QString &title)
{
    for (int i = 0; i < m_list->count(); ++i)
        if (m_list->item(i)->text() == title) {
            m_list->setCurrentRow(i);
            return true;
        }
    return false;
}

QStringList TranscriptPanel::titles() const
{
    QStringList out;
    for (int i = 0; i < m_list->count(); ++i)
        out << m_list->item(i)->text();
    return out;
}

QString TranscriptPanel::text() const { return m_edit->toPlainText(); }

void TranscriptPanel::setText(const QString &text)
{
    m_edit->setPlainText(text);
}

bool TranscriptPanel::save()
{
    m_saveTimer->stop();
    if (m_file.isEmpty() || m_loading || (m_file == m_recordingFile && m_tool->isBusy()))
        return true;
    // a recording without text yet (0.64): no empty text in its place (it would lose its Transcribe button)
    if (!QFileInfo::exists(m_file))
        return true;
    QFile cur(m_file);
    const QByteArray now = m_edit->toPlainText().toUtf8();
    if (cur.open(QIODevice::ReadOnly) && cur.readAll() == now)
        return true;
    cur.close();
    // 0.65.0 (the audit's F01, found for the transcripts too): written and checked; a failure was not seen
    QString why;
    if (!qb::safesave::writeFile(m_file, now, &why)) {
        m_status->setText(tr("The text could not be saved: %1").arg(why));
        return false;
    }
    return true;
}

bool TranscriptPanel::saveOrKeep()
{
    if (save())
        return true;
    // 1.7 (W4b): the program's own data folder, which the host names (Windows: inside the portable program folder;
    // Linux: the same ~/.local/share/Quillbinder/Emergency as before)
    qb::tools::ToolHost *host = m_tool->host();
    const QString dir = host ? QDir::cleanPath(host->dataDir(m_tool->id()) + QStringLiteral("/../../Emergency"))
                             : QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Quillbinder/Emergency");
    QDir().mkpath(dir);
    const QString target = dir + QLatin1Char('/') + QFileInfo(m_file).completeBaseName() + QStringLiteral(" (transcript, ")
                           + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss")) + QStringLiteral(").txt");
    if (!qb::safesave::writeFile(target, m_edit->toPlainText().toUtf8()))
        return false;
    m_emergency = target;
    m_status->setText(tr("The text could not be saved; a copy is in %1").arg(QDir::toNativeSeparators(target)));
    return true;
}

bool TranscriptPanel::rename(const QString &title)
{
    if (m_file.isEmpty() || (m_file == m_recordingFile && m_tool->isBusy()))
        return false;
    if (!save())
        return false; // 0.65.0: renamed only once its text is saved
    QString safe = title;
    safe.replace(QLatin1Char('/'), QLatin1Char('-'));
    const QString target = QFileInfo(m_file).absolutePath() + QLatin1Char('/') + safe + QStringLiteral(".txt");
    // the recording with the same name goes along (0.64)
    const QString wav = QFileInfo(m_file).absolutePath() + QLatin1Char('/') + QFileInfo(m_file).completeBaseName() + QStringLiteral(".wav");
    const QString wavTarget = QFileInfo(target).absolutePath() + QLatin1Char('/') + safe + QStringLiteral(".wav");
    const bool hasText = QFileInfo::exists(m_file), hasWav = QFileInfo::exists(wav);
    if (hasWav)
        m_tool->forgetQueued(wav);   // TRANSCRIPTION-15: a waiting recording that is renamed leaves the queue
    if (QFileInfo::exists(target) || (hasWav && QFileInfo::exists(wavTarget)) || (!hasText && !hasWav))
        return false;
    if (hasText && !QFile::rename(m_file, target))
        return false;
    if (hasWav)
        QFile::rename(wav, wavTarget);
    m_file = target;
    refresh();
    return true;
}

bool TranscriptPanel::remove(bool ask)
{
    if (m_file.isEmpty() || (m_file == m_recordingFile && m_tool->isBusy()))
        return false;
    if (ask && !QB_TEST_ENV_SET("QB_NO_DIALOGS")
        && qb::ask::question(this, tr("Speech Transcription"),
                                 tr("Move \"%1\" to the trash?").arg(QFileInfo(m_file).completeBaseName()), QMessageBox::Yes | QMessageBox::No, QMessageBox::No, tr("Move to Trash"))
               != QMessageBox::Yes)
        return false;
    m_saveTimer->stop();
    const QString f = m_file;
    m_file.clear();
    // the text and its recording (0.64)
    const QString wav = QFileInfo(f).absolutePath() + QLatin1Char('/') + QFileInfo(f).completeBaseName() + QStringLiteral(".wav");
    m_tool->forgetQueued(wav);   // TRANSCRIPTION-15
    QStringList kept;
    for (const QString &x : {f, wav}) {
        if (!QFileInfo::exists(x) || QFile::moveToTrash(x))
            continue;
        // TRANSCRIPTION-7: the trash cannot take it (a USB stick, a network drive): never deleted for good without asking
        const bool forGood = ask && !QB_TEST_ENV_SET("QB_NO_DIALOGS")
                             && qb::ask::question(this, tr("Speech Transcription"),
                                                  tr("The trash cannot take \"%1\" on this drive. Delete it for good?").arg(QFileInfo(x).fileName()),
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No, tr("Delete for Good"))
                                    == QMessageBox::Yes;
        if (forGood)
            QFile::remove(x);
        else
            kept << QFileInfo(x).fileName();
    }
    if (!kept.isEmpty())
        m_status->setText(tr("Kept, because the trash cannot take it: %1").arg(kept.join(QStringLiteral(", "))));
    m_loading = true;
    m_edit->clear();
    m_loading = false;
    refresh();
    return true;
}

void TranscriptPanel::copyAll()
{
    QApplication::clipboard()->setText(m_edit->toPlainText());
    m_status->setText(tr("The text is on the clipboard."));
}

bool TranscriptPanel::insertAtCursor()
{
    QString text = m_edit->textCursor().selectedText();
    text.replace(QChar(0x2029), QLatin1Char('\n')).replace(QChar(0x2028), QLatin1Char('\n'));
    if (text.isEmpty())
        text = m_edit->toPlainText();
    if (text.trimmed().isEmpty())
        return false;
    qb::tools::ToolHost *h = m_tool->host();
    if (!h || !h->canInsertText()) {
        m_status->setText(tr("Open a text in the editor first, and click into it where the transcription should go."));
        return false;
    }
    if (!h->insertText(text))    // the host puts it at the cursor as one undo step
        return false;
    m_status->setText(tr("The text was inserted at the cursor."));
    return true;
}

QString TranscriptPanel::status() const { return m_status->text(); }

void TranscriptPanel::recordingStarted(const QString &file)
{
    saveOrKeep();
    m_recordingFile = file;
    refresh();
    selectTranscript(QFileInfo(file).completeBaseName());
    if (m_file != file)
        load(file);
    m_edit->setReadOnly(true);
    m_level->setValue(0);
    m_level->show();
    setRecording(true);
}

void TranscriptPanel::transcriptionStarted(const QString &file)
{
    saveOrKeep();
    m_recordingFile = file;
    refresh();
    selectTranscript(QFileInfo(file).completeBaseName());
    if (m_file != file)
        load(file);
    m_edit->setReadOnly(true);
    updateButtons();
}

void TranscriptPanel::transcriptionFinished(const QString &file)
{
    m_recordingFile.clear();
    refresh();
    if (m_file == file)
        load(file);
    updateButtons();
}

int TranscriptPanel::pendingCount() const { return m_pending; }

void TranscriptPanel::appendPiece(const QString &added)
{
    if (m_file != m_recordingFile)
        return;
    m_loading = true;
    QTextCursor c(m_edit->document());
    c.movePosition(QTextCursor::End);
    c.insertText(added);
    m_edit->ensureCursorVisible();
    m_loading = false;
}

void TranscriptPanel::setLevel(float level)
{
    m_level->setValue(qRound(level * 100));
}

void TranscriptPanel::setState(const QString &state)
{
    QString text;
    if (state.isEmpty()) {
        text = m_tool->installedModelFile().isEmpty()
                   ? tr("Recording works without the speech model. To write the text of a recording, the model is needed: "
                        "press the struck-through Transcribe to download it.")
                   : tr("Ready. Press the microphone (toolbar or above) to record; the text is written afterwards with Transcribe.");
    } else if (state == QLatin1String("loading")) {
        text = tr("Loading the model ...");
    } else if (state == QLatin1String("recording")) {
        text = tr("Recording: the text is written afterwards, with Transcribe in the list. Press the microphone again to stop.");
    } else if (state.startsWith(QLatin1String("reading"))) {
        m_percent = qBound(0, state.section(QLatin1Char(' '), 1).toInt(), 100);
        text = tr("Writing the text of the recording: %1 % read ...").arg(m_percent);
    } else if (state.startsWith(QLatin1String("transcribing"))) {
        text = tr("Writing the last pieces (%1 waiting) ...").arg(state.section(QLatin1Char(' '), 1));
    } else if (state == QLatin1String("finished")) {
        text = tr("Finished. The text can be edited and copied now.");
    } else if (state.startsWith(QLatin1String("error "))) {
        text = state.mid(6);
    }
    if (!state.startsWith(QLatin1String("reading")) && !state.startsWith(QLatin1String("transcribing")))
        m_percent = state == QLatin1String("loading") && m_tool->isTranscribingRecording() ? 0 : -1;
    m_status->setText(text);
    updateButtons();
}

int TranscriptPanel::transcribeProgress() const { return m_tool->isTranscribingRecording() ? qMax(0, m_percent) : -1; }

void TranscriptPanel::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    refreshModelState();   // looked at again as the panel appears (it is not looked at while the panel is hidden)
}

void TranscriptPanel::refreshModelState()
{
    // TRANSCRIPTION-14: a model file on a network drive may be slow to answer: nothing is asked while the panel is hidden, and
    // the file is looked at in a thread of its own (one at a time); the answer is used when it comes
    if ((!isVisible() && !m_forceModelCheck) || m_probing)
        return;
    m_probing = true;
    const SpeechTool::ModelProbe probe = m_tool->probeModel();
    auto missing = std::make_shared<bool>(false);
    QThread *t = QThread::create([probe, missing] { *missing = SpeechTool::probeMissing(probe); });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    connect(t, &QThread::finished, this, [this, missing] {
        m_probing = false;
        if (*missing == m_modelMissing)
            return;
        m_modelMissing = *missing;
        refresh();   // the lines' buttons are made anew
        if (!m_tool->isBusy())
            setState(QString());
    });
    t->start();
}

void TranscriptPanel::setRecording(bool on)
{
    QSignalBlocker block(m_record);
    m_record->setChecked(on);
    m_record->setIcon(QIcon::fromTheme(on ? QStringLiteral("media-record") : QStringLiteral("audio-input-microphone")));
    if (!on) {
        m_level->hide();
        if (!m_tool->isBusy()) {
            const bool shown = m_file == m_recordingFile && !m_file.isEmpty();
            m_recordingFile.clear();
            if (shown) {
                // a recording made with Record only has no text yet: its line gets the Transcribe button
                refresh();
                load(m_file);
            }
        }
    }
    updateButtons();
}

void TranscriptPanel::updateButtons()
{
    // TRANSCRIPTION-4: no recording while a text is being written (the engine works on one thing at a time): the button says so
    const bool blocked = m_tool->isBusy() && !m_tool->isRecording();
    m_record->setEnabled(!blocked);
    m_record->setToolTip(blocked ? tr("A transcription is running. Cancel it to record.") : tr("Start or stop speech transcription"));
    const bool has = !m_file.isEmpty();
    const bool locked = has && m_file == m_recordingFile && m_tool->isBusy();
    m_rename->setEnabled(has && !locked);
    m_delete->setEnabled(has && !locked);
    m_copy->setEnabled(has && QFileInfo::exists(m_file));
    m_insert->setEnabled(has && !m_edit->toPlainText().trimmed().isEmpty());
    m_transcribeAll->setVisible(m_pending > 0);
    // while there is no model the button stays usable: it opens the download window (the text is struck through)
    m_transcribeAll->setEnabled(m_pending > 0 && (m_modelMissing || !m_tool->isBusy()));
    QFont f = m_transcribeAll->font();
    f.setStrikeOut(m_modelMissing);
    m_transcribeAll->setFont(f);
    const bool writing = m_tool->isTranscribingRecording();
    m_transProgress->setVisible(writing);
    m_transCancel->setVisible(writing);
    if (writing)
        m_transProgress->setValue(qMax(0, m_percent));
}

// ==================================================================== File > Options > Speech

namespace {

class SpeechOptions : public QObject, public OptionsSection
{
    // 0.70.0: its texts in their own translation context (the class has no Q_OBJECT, so tr() was QObject's)
    static QString tr(const char *s, const char *c = nullptr, int n = -1) { return QCoreApplication::translate("SpeechOptions", s, c, n); }
    // 0.100.0 (item 143): a note of one line: the first sentence of a longer text, else the text cut at a word (the whole text
    // is the tool tip)
    static QString oneLine(const QString &text, int max = 100)
    {
        const QString plain = text.simplified();
        if (plain.size() <= max)
            return plain;
        const int dot = plain.indexOf(QRegularExpression(QStringLiteral("[.!?](\\s|$)")));
        if (dot > 0 && dot + 1 <= max)
            return plain.left(dot + 1);
        const int paren = plain.lastIndexOf(QStringLiteral(" ("), max);
        if (paren >= 30)
            return plain.left(paren);
        QString cut = plain.left(max - 3);
        const int space = cut.lastIndexOf(QLatin1Char(' '));
        if (space > max / 2)
            cut = cut.left(space);
        return cut + QStringLiteral("...");
    }
public:
    SpeechOptions(SpeechTool *tool, QWidget *parent);
    QWidget *widget() override { return m_w; }
    void apply() override;

private:
    void showModel();
    void fillDevices();
    void updateLanguageNote();

    SpeechTool *m_tool;
    QWidget *m_w;
    QComboBox *m_device, *m_accuracy, *m_main, *m_fallback, *m_sensitivity, *m_input;
    QLabel *m_installed, *m_message, *m_deviceNote, *m_langNote, *m_speed;
    QPushButton *m_models, *m_speedTest;
    QLineEdit *m_folder;
    QLabel *m_shared;
    QWidget *m_aiPanel = nullptr;
    QDoubleSpinBox *m_pause, *m_paragraph;
    QCheckBox *m_keepOriginal, *m_guard, *m_context, *m_deleteAfter;
    QPlainTextEdit *m_hint;
};

SpeechOptions::SpeechOptions(SpeechTool *tool, QWidget *parent) : QObject(nullptr), m_tool(tool)
{
    m_w = new QWidget(parent);
    m_w->setObjectName(QStringLiteral("speechOptions"));
    auto *lay = new QVBoxLayout(m_w);
    auto note = [this](const QString &text = QString()) {
        auto *l = new QLabel(text, m_w);
        l->setWordWrap(true);
        QFont f = l->font();
        f.setPointSizeF(f.pointSizeF() * 0.92);
        l->setFont(f);
        return l;
    };

    // 0.100.0 (item 143): the page keeps the AI note and a "Details..." link; the explanations are in Help > About, tab AI models
    {
        auto *row = new QWidget(m_w);
        row->setObjectName(QStringLiteral("aiNoteRow"));
        auto *h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        auto *aiNote = new QLabel(tr("Made by an AI model on this computer."), row);
        aiNote->setObjectName(QStringLiteral("aiNote"));
        h->addWidget(aiNote);
        auto *details = new QPushButton(tr("Details..."), row);
        details->setObjectName(QStringLiteral("detailsLink"));
        details->setProperty("aboutPart", QStringLiteral("speech"));
        details->setFlat(true);
        details->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        details->setCursor(Qt::PointingHandCursor);
        QFont df = details->font();
        df.setUnderline(true);
        details->setFont(df);
        details->setToolTip(tr("More about this in Help > About, tab AI models"));
        connect(details, &QPushButton::clicked, details, [this] {
            // (the main window's own slot: it shows About at the part of the tab; a program without it shows nothing)
            if (m_tool->host() && m_tool->host()->window())
                QMetaObject::invokeMethod(m_tool->host()->window(), "showAboutPart", Q_ARG(QString, QStringLiteral("speech")));
        });
        h->addWidget(details);
        h->addStretch(1);
        lay->addWidget(row);
    }

    // ---- model
    auto *modelBox = new QGroupBox(tr("Model (speech recognition on this computer)"), m_w);
    auto *mf = new QFormLayout(modelBox);
    // 1.10: the program's panel: the AI engine ("Install the Engine", "Install from File...") and the models of its catalog
    if (m_tool->host() && m_tool->host()->apiVersion() >= 130) {
        m_aiPanel = m_tool->host()->aiPanel({QStringLiteral("asr")}, modelBox);
        if (m_aiPanel) {
            m_aiPanel->setObjectName(QStringLiteral("speechAiPanel"));
            mf->addRow(m_aiPanel);
            // the panel's signal changed() (engine or a model installed or removed) goes through the tool's own signal
            connect(m_aiPanel, SIGNAL(changed()), m_tool, SIGNAL(aiChanged()));
            connect(m_tool, &SpeechTool::aiChanged, this, [this] {
                showModel();
                fillDevices();
            });
        }
    }
    // 0.100.0 (item 140): one model. The program's panel above lists it (download, check, removal); the line below says which
    // model is in use, and the button opens the program's download window
    m_installed = note();
    m_installed->setObjectName(QStringLiteral("speechInstalled"));
    mf->addRow(tr("In use:"), m_installed);
    m_models = new QPushButton(tr("Download Window…"), modelBox);
    m_models->setObjectName(QStringLiteral("speechModels"));
    m_models->setToolTip(tr("The program's window that downloads, checks and removes the models of the AI functions"));
    mf->addRow(QString(), m_models);
    m_message = note();
    m_message->setObjectName(QStringLiteral("speechMessage"));
    mf->addRow(QString(), m_message);
    lay->addWidget(modelBox);

    // ---- processing
    auto *procBox = new QGroupBox(tr("Processing"), m_w);
    auto *pf = new QFormLayout(procBox);
    m_device = new QComboBox(procBox);
    m_device->setObjectName(QStringLiteral("speechDevice"));
    pf->addRow(tr("Compute on:"), m_device);
    m_deviceNote = note();
    pf->addRow(QString(), m_deviceNote);
    // 1.10 (decision 9): the cores and the time after which an unused model is unloaded are the program's one setting
    m_shared = note(tr("Processor cores and unloading: File > Options > General > AI Models."));
    m_shared->setToolTip(tr("The number of processor cores and the time after which a model that is not used is unloaded are set "
                            "for all AI functions together, in File > Options > General > AI Models."));
    m_shared->setObjectName(QStringLiteral("speechSharedSettings"));
    pf->addRow(m_shared);
    m_accuracy = new QComboBox(procBox);
    m_accuracy->setObjectName(QStringLiteral("speechAccuracy"));
    m_accuracy->addItem(tr("Fast"));
    m_accuracy->addItem(tr("Careful (slower: weighs several possible texts, finds the language of each piece)"));
    pf->addRow(tr("Accuracy:"), m_accuracy);
    m_speedTest = new QPushButton(tr("Speed Test"), procBox);
    m_speedTest->setObjectName(QStringLiteral("speechSpeedTest"));
    m_speed = note();
    m_speed->setObjectName(QStringLiteral("speechSpeed"));
    auto *speedRow = new QHBoxLayout;
    speedRow->addWidget(m_speedTest);
    speedRow->addWidget(m_speed, 1);
    pf->addRow(QString(), speedRow);
    lay->addWidget(procBox);

    // ---- languages
    auto *langBox = new QGroupBox(tr("Languages"), m_w);
    auto *lf = new QFormLayout(langBox);
    m_main = new QComboBox(langBox);
    m_main->setObjectName(QStringLiteral("speechMain"));
    m_fallback = new QComboBox(langBox);
    m_fallback->setObjectName(QStringLiteral("speechFallback"));
    m_fallback->addItem(tr("(none)"), QString());
    QList<speech::Language> langs = speech::supportedLanguages(); // 0.108.0: English and German
    std::sort(langs.begin(), langs.end(), [](const speech::Language &a, const speech::Language &b) { return a.name < b.name; });
    for (const speech::Language &l : langs) {
        m_main->addItem(l.name, l.code);
        m_fallback->addItem(l.name, l.code);
    }
    lf->addRow(tr("Main language (the text):"), m_main);
    lf->addRow(tr("Fallback (also spoken):"), m_fallback);
    m_langNote = note();
    m_langNote->setObjectName(QStringLiteral("speechLanguageNote"));
    lf->addRow(QString(), m_langNote);
    m_keepOriginal = new QCheckBox(tr("Keep what was said beside a translation, in brackets (takes longer)"), langBox);
    m_keepOriginal->setObjectName(QStringLiteral("speechKeepOriginal"));
    lf->addRow(QString(), m_keepOriginal);
    m_hint = new QPlainTextEdit(langBox);
    m_hint->setObjectName(QStringLiteral("speechHint"));
    m_hint->setMaximumHeight(70);
    m_hint->setPlaceholderText(tr("Names and words you use, in the main language's spelling: Eleanor, Brackwater, Bahnhof ..."));
    lf->addRow(tr("Hint words:"), m_hint);
    lay->addWidget(langBox);

    // ---- microphone and pauses
    auto *micBox = new QGroupBox(tr("Microphone and pauses"), m_w);
    auto *xf = new QFormLayout(micBox);
    m_input = new QComboBox(micBox);
    m_input->setObjectName(QStringLiteral("speechInput"));
    xf->addRow(tr("Microphone:"), m_input);
    m_sensitivity = new QComboBox(micBox);
    m_sensitivity->setObjectName(QStringLiteral("speechSensitivity"));
    m_sensitivity->addItems({tr("Low (noisy room)"), tr("Medium"), tr("High (quiet voice)")});
    xf->addRow(tr("Sensitivity:"), m_sensitivity);
    m_pause = new QDoubleSpinBox(micBox);
    m_pause->setObjectName(QStringLiteral("speechPause"));
    m_pause->setRange(0.3, 3.0);
    m_pause->setSingleStep(0.1);
    m_pause->setDecimals(1);
    m_pause->setSuffix(tr(" s"));
    xf->addRow(tr("A pause that ends a piece:"), m_pause);
    m_paragraph = new QDoubleSpinBox(micBox);
    m_paragraph->setObjectName(QStringLiteral("speechParagraph"));
    m_paragraph->setRange(0, 30);
    m_paragraph->setSingleStep(0.5);
    m_paragraph->setDecimals(1);
    m_paragraph->setSuffix(tr(" s"));
    m_paragraph->setSpecialValueText(tr("never"));
    xf->addRow(tr("New paragraph after a pause of:"), m_paragraph);
    lay->addWidget(micBox);

    // ---- files and advanced
    auto *fileBox = new QGroupBox(tr("Transcriptions"), m_w);
    auto *fv = new QVBoxLayout(fileBox);
    auto *ff = new QHBoxLayout;
    m_folder = new QLineEdit(fileBox);
    m_folder->setObjectName(QStringLiteral("speechFolder"));
    auto *choose = new QPushButton(tr("Choose…"), fileBox);
    ff->addWidget(new QLabel(tr("Folder:"), fileBox));
    ff->addWidget(m_folder, 1);
    ff->addWidget(choose);
    fv->addLayout(ff);
    m_deleteAfter = new QCheckBox(tr("Delete a recording once its text is written"), fileBox);
    m_deleteAfter->setObjectName(QStringLiteral("speechDeleteAfter"));
    fv->addWidget(m_deleteAfter);
    m_folder->setToolTip(tr("Recordings are kept in the folder above, beside the texts (about 1.9 MB per minute). To "
                            "transcribe a recording on another computer, choose a folder your sync program keeps the "
                            "same on both."));
    lay->addWidget(fileBox);
    auto *advBox = new QGroupBox(tr("Advanced"), m_w);
    auto *af = new QVBoxLayout(advBox);
    m_guard = new QCheckBox(tr("Leave out text in silence and noise (whisper sometimes invents text there)"), advBox);
    m_guard->setObjectName(QStringLiteral("speechGuard"));
    m_context = new QCheckBox(tr("Use the text before as context for the next piece (smoother, but mistakes can repeat)"), advBox);
    m_context->setObjectName(QStringLiteral("speechContext"));
    af->addWidget(m_guard);
    af->addWidget(m_context);
    lay->addWidget(advBox);
    lay->addStretch(1);

    // ---- values
    const speech::EngineSettings s = m_tool->engineSettings();
    m_main->setCurrentIndex(qMax(0, m_main->findData(s.mainLanguage)));
    m_fallback->setCurrentIndex(qMax(0, m_fallback->findData(s.fallbackLanguage)));
    m_accuracy->setCurrentIndex(s.careful ? 1 : 0);
    m_keepOriginal->setChecked(s.keepOriginal);
    m_hint->setPlainText(s.hint);
    m_sensitivity->setCurrentIndex(s.sensitivity);
    m_pause->setValue(s.pauseMs / 1000.0);
    m_paragraph->setValue(s.paragraphMs / 1000.0);
    m_folder->setText(m_tool->folder());
    m_guard->setChecked(s.silenceGuard);
    m_context->setChecked(s.useContext);
    m_deleteAfter->setChecked(m_tool->setting(QStringLiteral("deleteRecording"), false).toBool());

    // microphones and graphics cards need the engine; without it the lists say why
    QString error;
    speech::EngineInterface *e = m_tool->engine(&error);
    m_input->addItem(tr("The system's default input"), QByteArray());
    if (e)
        for (const speech::AudioInput &in : e->audioInputs())
            m_input->addItem(in.name, in.id);
    m_input->setCurrentIndex(qMax(0, m_input->findData(s.audioInput)));
    fillDevices();
    showModel();
    updateLanguageNote();
    if (!error.isEmpty())
        m_message->setText(error);

    connect(m_main, qOverload<int>(&QComboBox::currentIndexChanged), this, &SpeechOptions::updateLanguageNote);
    connect(m_fallback, qOverload<int>(&QComboBox::currentIndexChanged), this, &SpeechOptions::updateLanguageNote);
    connect(choose, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(m_w, tr("Folder of the Transcriptions"), m_folder->text());
        if (!d.isEmpty())
            m_folder->setText(d);
    });
    connect(m_models, &QPushButton::clicked, this, [this] { m_tool->showModelWindow(); });
    connect(m_speedTest, &QPushButton::clicked, this, [this] {
        apply();
        QString err;
        speech::EngineInterface *eng = m_tool->engine(&err);
        if (!eng || m_tool->installedModelFile().isEmpty()) {
            m_speed->setText(eng ? tr("Install a model first.") : err);
            return;
        }
        m_speedTest->setEnabled(false);
        m_speed->setText(tr("Measuring ..."));
        auto res = std::make_shared<speech::TestResult>();
        const speech::EngineSettings st = m_tool->engineSettings();
        const QString sample = m_tool->samplePath();
        qb::tools::ToolHost *host = m_tool->host();
        QThread *t = QThread::create([eng, st, sample, res, host] {
            if (host)
                host->lowerThreadPriority();   // the AI's work runs at a low priority (tool interface 1.3)
            *res = eng->transcribeFile(sample, st, false);
        });
        connect(t, &QThread::finished, this, [this, t, res] {
            t->deleteLater();
            m_speedTest->setEnabled(true);
            if (!res->ok) {
                m_speed->setText(res->error);
                return;
            }
            const double ratio = res->audioSeconds > 0 ? res->seconds / res->audioSeconds : 0;
            m_speed->setText(tr("%1 s of speech took %2 s (%3 × the time of the speech; loading the model %4 s). %5")
                                 .arg(res->audioSeconds, 0, 'f', 1)
                                 .arg(res->seconds, 0, 'f', 1)
                                 .arg(ratio, 0, 'f', 2)
                                 .arg(res->loadSeconds, 0, 'f', 1)
                                 .arg(ratio <= 0.8 ? tr("It keeps up with speech.")
                                                   : tr("It is slower than speech: the text falls behind in long stretches.")));
        });
        t->start();
    });
}

void SpeechOptions::showModel()
{
    const QString file = m_tool->installedModelFile();
    if (file.isEmpty()) {
        m_installed->setText(tr("no model yet (Transcribe is struck through until it is downloaded)"));
    } else if (m_tool->installedModelId() == QLatin1String("file")) {
        m_installed->setText(tr("%1 (%2), provided by the add-on \"Transcription Model\"")
                                 .arg(QFileInfo(file).fileName(), sizeText(QFileInfo(file).size())));
    } else {
        m_installed->setText(tr("Whisper large-v3-turbo, 8 bit (%1, %2)").arg(sizeText(QFileInfo(file).size()), QFileInfo(file).fileName()));
    }
}

void SpeechOptions::fillDevices()
{
    // 1.10 (item 117): the program's list: Automatic, the processor, and the graphics cards the AI engine found (Vulkan)
    // (a list that still says "Checking ..." keeps the stored choice)
    const QString shown = m_device->count() ? m_device->currentData().toString() : QString();
    const QString chosen = !shown.isEmpty() && shown != QLatin1String("checking")
        ? shown
        : m_tool->setting(QStringLiteral("device"), QStringLiteral("auto")).toString();
    m_device->clear();
    qb::tools::ToolHost *host = m_tool->host();
    // the cards are known once the engine is loaded (null: not installed). 0.100.0 (STF4b): a program of interface 1.4 loads it and
    // reads its cards in a work thread of its own and answers "checking" meanwhile; the list is asked again until it is there
    if (host && host->apiVersion() >= 130 && host->apiVersion() < 140)
        host->aiEngine(QBAI_API_VERSION);
    const QList<QPair<QString, QString>> choices = host && host->apiVersion() >= 130 ? host->aiDeviceChoices()
                                                                                    : QList<QPair<QString, QString>>();
    if (choices.size() == 1 && choices.first().first == QLatin1String("checking")) {
        m_device->addItem(choices.first().second, QStringLiteral("checking"));
        m_device->setEnabled(false);
        const QString wait = tr("Checking the AI engine and the graphics cards ...");
        m_deviceNote->setText(wait);
        m_deviceNote->setToolTip(QString());
        m_device->setToolTip(wait);
        QTimer::singleShot(200, this, [this, page = QPointer<QWidget>(m_w)] {
            if (page)
                fillDevices();
        });
        return;
    }
    m_device->setEnabled(true);
    for (const auto &c : choices)
        m_device->addItem(c.second, c.first);
    if (m_device->count() == 0) {
        m_device->addItem(tr("Automatic"), QStringLiteral("auto"));
        m_device->addItem(tr("Processor (CPU)"), QStringLiteral("cpu"));
    }
    // (one short line; the whole sentence is the tool tip of the list)
    const QString deviceText = m_device->count() <= 2
        ? tr("No graphics card that the AI engine can use (Vulkan) was found, or the engine is not installed; "
             "the processor computes.")
        : tr("Automatic takes a graphics card with enough free memory for the model, else the processor. "
             "A graphics card is usually much faster; the speed test shows how much on this computer.");
    m_deviceNote->setText(oneLine(deviceText));
    m_deviceNote->setToolTip(deviceText);
    m_device->setToolTip(deviceText);
    int idx = m_device->findData(chosen);
    if (idx < 0) {
        // a card that is not there now stays named (it may be back later) but is not offered silently
        idx = 0;
    }
    m_device->setCurrentIndex(idx);
}

void SpeechOptions::updateLanguageNote()
{
    const QString mainLang = m_main->currentData().toString();
    const QString fb = m_fallback->currentData().toString();
    const speech::ModelHeader header = speech::readModelHeader(m_tool->installedModelFile());
    const bool translates = !header.ok || header.translates();   // the standard model (turbo) cannot translate
    QString t;
    if (fb.isEmpty() || fb == mainLang)
        t = tr("Everything is written in %1.").arg(speech::languageName(mainLang));
    else if (speech::canTranslate(mainLang, fb, translates))
        t = tr("What you say in %1 is written in English (translated). Words of %1 inside English sentences usually come "
               "out in English too.")
                .arg(speech::languageName(fb));
    else if (!translates)
        t = tr("This model cannot translate: what you say in %1 stays in %1.").arg(speech::languageName(fb));
    else
        t = tr("whisper translates only into English: with %1 as the main language, what you say in %2 stays in %2.")
                .arg(speech::languageName(mainLang), speech::languageName(fb));
    m_langNote->setText(oneLine(t));
    m_langNote->setToolTip(t);
    m_keepOriginal->setEnabled(speech::canTranslate(mainLang, fb, translates));
}

void SpeechOptions::apply()
{
    if (m_device->currentData().toString() != QLatin1String("checking"))   // (STF4b) the list is not there yet: the choice stays
        m_tool->setSetting(QStringLiteral("device"), m_device->currentData().toString());
    m_tool->setSetting(QStringLiteral("careful"), m_accuracy->currentIndex() == 1);
    m_tool->setSetting(QStringLiteral("main"), m_main->currentData().toString());
    m_tool->setSetting(QStringLiteral("fallback"), m_fallback->currentData().toString());
    m_tool->setSetting(QStringLiteral("keepOriginal"), m_keepOriginal->isChecked());
    m_tool->setSetting(QStringLiteral("hint"), m_hint->toPlainText().trimmed());
    m_tool->setSetting(QStringLiteral("audioInput"), m_input->currentData().toByteArray());
    m_tool->setSetting(QStringLiteral("sensitivity"), m_sensitivity->currentIndex());
    m_tool->setSetting(QStringLiteral("pauseMs"), qRound(m_pause->value() * 1000));
    m_tool->setSetting(QStringLiteral("paragraphMs"), qRound(m_paragraph->value() * 1000));
    const QString folder = m_folder->text().trimmed();
    m_tool->setSetting(QStringLiteral("folder"), folder == speech::defaultFolder() ? QString() : folder);
    m_tool->setSetting(QStringLiteral("silenceGuard"), m_guard->isChecked());
    m_tool->setSetting(QStringLiteral("useContext"), m_context->isChecked());
    m_tool->setSetting(QStringLiteral("deleteRecording"), m_deleteAfter->isChecked());
    if (m_tool->panel())
        m_tool->panel()->refresh();
}

} // namespace

OptionsSection *SpeechTool::createOptions(QWidget *parent)
{
    return m_host ? new SpeechOptions(this, parent) : nullptr;
}
