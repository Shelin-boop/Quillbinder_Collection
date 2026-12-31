#include "TranscriptionModel.h"

#include "core/TestSwitches.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <QtEndian>

#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>

using namespace qb::tools;

namespace {

const char *const kTool = "transcription-model";

}

namespace transcriptionmodel {

// TRANSCRIPTION-1: the program file that runs the check: the AppImage when there is one (an installed program update starts
// through it as well), else this process's file. The check option is handled before the program's loader looks at its state
// (main.cpp), so that a check never switches a program update off.
QString checkProgram()
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    return appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage;
}

} // namespace transcriptionmodel

namespace {

QString sizeText(qint64 bytes)
{
    if (bytes >= 1000LL * 1000 * 1000)
        return QObject::tr("%1 GB").arg(bytes / 1e9, 0, 'f', 1);
    return QObject::tr("%1 MB").arg(qRound64(bytes / 1e6));
}

// the test recording: Speech Transcription's own (speech/samples/jfk.wav, a public-domain recording of 11 seconds)
QString samplePath(ToolHost *host)
{
    const QString env = QB_TEST_ENV("QB_SPEECH_SAMPLE");
    if (!env.isEmpty())
        return env;
    for (const QString &d : host ? host->contentDirs(QStringLiteral("speech")) : QStringList()) {
        const QString f = d + QStringLiteral("/samples/jfk.wav");
        if (QFileInfo::exists(f))
            return f;
    }
    return QString();
}

} // namespace

namespace transcriptionmodel {

Header readHeader(const QString &file)
{
    Header h;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) {
        h.error = QObject::tr("The file cannot be read: %1").arg(f.errorString());
        return h;
    }
    const QByteArray d = f.read(48);
    if (d.size() < 48) {
        h.error = QObject::tr("The file is too short to be a model.");
        return h;
    }
    const auto *p = reinterpret_cast<const uchar *>(d.constData());
    if (qFromLittleEndian<quint32>(p) != 0x67676d6cu) {
        h.error = QObject::tr("The file is not a model in whisper.cpp's format (ggml).");
        return h;
    }
    int v[11];
    for (int i = 0; i < 11; ++i)
        v[i] = qFromLittleEndian<qint32>(p + 4 + 4 * i);
    const int vocab = v[0], audioLayers = v[4], textLayers = v[8], mels = v[9];
    if (vocab < 50000 || vocab > 60000 || audioLayers <= 0 || audioLayers > 64 || textLayers <= 0 || textLayers > 64
        || (mels != 80 && mels != 128)) {
        h.error = QObject::tr("The model's description in the file makes no sense (it may be damaged).");
        return h;
    }
    if (vocab < 51865) {
        h.error = QObject::tr("The model knows English only; Speech Transcription needs one for many languages.");
        return h;
    }
    h.ok = true;
    h.kind = audioLayers == 32 && textLayers == 4 ? QStringLiteral("large-v3-turbo")
             : audioLayers == 32                  ? (mels == 128 ? QStringLiteral("large-v3") : QStringLiteral("large"))
             : audioLayers == 24                  ? QStringLiteral("medium")
             : audioLayers == 12                  ? QStringLiteral("small")
             : audioLayers == 6                   ? QStringLiteral("base")
                                                  : QStringLiteral("tiny");
    return h;
}

// the child's limits (Linux; the numbers are public so that a check can look at them)
qint64 addressSpaceLimit(qint64 modelBytes)
{
    // the model is mapped once and the engine holds a working copy and its buffers; the libraries (Qt, the graphics drivers'
    // address ranges) need a few GB of address space without using memory
    return qMax<qint64>(8LL << 30, 3 * qMax<qint64>(0, modelBytes) + (6LL << 30));
}

qint64 cpuSecondsLimit(int timeoutSeconds)
{
    return qint64(qMax(1, timeoutSeconds)) * qMax(1, QThread::idealThreadCount());
}

Check::Check(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<transcriptionmodel::Outcome>();
}

Outcome Check::outcomeOf(const QString &line, bool ended) const
{
    Outcome o;
    if (m_cancelled) {
        o.error = tr("The check was stopped.");
    } else if (m_timedOut) {
        o.error = tr("The test transcription took too long: the model is not used.");
    } else if (ended) {
        // no answer: the process ended on the file (a crash, or the system stopped it for lack of memory)
        o.crashed = true;
        o.error = tr("The test transcription ended without an answer: the file is damaged, or this computer cannot run it. "
                     "The model is not used.");
    } else if (line.startsWith(QLatin1String("OK "))) {
        o.ok = true;
        o.text = line.mid(3);
    } else {
        o.error = tr("The model did not pass the test transcription: %1")
                      .arg(line.startsWith(QLatin1String("ERROR ")) ? line.mid(6) : tr("no answer"));
    }
    return o;
}

void Check::start(const QString &program, const QString &modelFile, const QString &wavFile, int timeoutSeconds)
{
    if (isRunning())
        return;
    m_cancelled = m_timedOut = false;
    // Android (1.0): an app cannot start its own program again: the check runs in the program's service of a process of its
    // own (ModelCheckService in AndroidManifest.xml, core/AsrCheck.h). The request goes into the app's folder "asr-check"; the
    // service's process writes its process id ("pid") there, then the result ("result.json"), and ends.
    Q_UNUSED(program)
    m_service = true;
    m_waited = 0;
    m_dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/asr-check");
    QDir(m_dir).removeRecursively();
    QSaveFile req(m_dir + QStringLiteral("/request.json"));
    QJsonObject request{{QStringLiteral("model"), modelFile}, {QStringLiteral("wav"), wavFile}};
    // (test builds, Android 0.109.0) the service's process starts with the app's own environment: the test switches the check
    // depends on go with the request (core/AsrCheck.cpp sets them there); a release build has none
    QJsonObject testEnv;
    for (const char *k : {"QB_AI_ENGINE_LIB", "QB_DATA_DIR"})
        if (QB_TEST_ENV_SET(k))
            testEnv.insert(QLatin1String(k), QB_TEST_ENV(k));
    if (!testEnv.isEmpty())
        request.insert(QStringLiteral("testEnv"), testEnv);
    const QByteArray bytes = QJsonDocument(request).toJson();
    if (!QDir().mkpath(m_dir) || !req.open(QIODevice::WriteOnly) || req.write(bytes) != bytes.size() || !req.commit()) {
        Outcome o;
        o.error = tr("The test transcription could not be started: its request could not be written into %1.").arg(m_dir);
        QTimer::singleShot(0, this, [this, o] { end(o); });
        return;
    }
    // (an older program for Android, without the service, has no such class: the call answers false)
    const jboolean started = QJniObject::callStaticMethod<jboolean>("io/github/shelin_boop/quillbinder/ModelCheckService", "start",
                                                                    "(Landroid/content/Context;)Z",
                                                                    QNativeInterface::QAndroidApplication::context().object());
    if (!started) {
        m_service = false;
        Outcome o;
        o.error = tr("The test transcription could not be started: it needs a newer version of %1 for Android.")
                      .arg(QCoreApplication::applicationName());
        QTimer::singleShot(0, this, [this, o] { end(o); });
        return;
    }
    m_poll = new QTimer(this);
    m_poll->setInterval(300);
    connect(m_poll, &QTimer::timeout, this, [this] { pollService(); });
    m_poll->start();
    QTimer::singleShot(timeoutSeconds * 1000, m_poll, [this] {
        if (m_service) {
            m_timedOut = true;
            stopService();
            finishService(QString(), true);
        }
    });
    return;
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    // TRANSCRIPTION-13: what the engine writes to the error output is of no use here (a crafted file can make it very long)
    m_process->setStandardErrorFile(QProcess::nullDevice());
    // low priority, and the first to be stopped when memory runs out: the program and the writer's text come first
    // TRANSCRIPTION-13: the limits are worked out here (the modifier runs between fork and exec and may only make plain system
    // calls): the address space (the model, the engine's buffers and the program's libraries, with room to spare) and the
    // processor time (all threads together: the wall-clock time of the check times the cores, so a runaway ends by itself)
    const rlim_t memoryLimit = rlim_t(addressSpaceLimit(QFileInfo(modelFile).size()));
    const rlim_t cpuLimit = rlim_t(cpuSecondsLimit(timeoutSeconds));
    m_process->setChildProcessModifier([memoryLimit, cpuLimit] {
        ::setpriority(PRIO_PROCESS, 0, 19);
        struct rlimit lim;
        lim.rlim_cur = lim.rlim_max = memoryLimit;
        ::setrlimit(RLIMIT_AS, &lim);
        lim.rlim_cur = lim.rlim_max = cpuLimit;
        ::setrlimit(RLIMIT_CPU, &lim);
        const int fd = ::open("/proc/self/oom_score_adj", O_WRONLY);
        if (fd >= 0) {
            const ssize_t n = ::write(fd, "1000", 4);
            Q_UNUSED(n);
            ::close(fd);
        }
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        const QString out = QString::fromUtf8(m_process->readAllStandardOutput());
        QString line;
        for (const QString &l : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
            if (l.startsWith(QLatin1String("OK ")) || l.startsWith(QLatin1String("ERROR ")))
                line = l.trimmed();
        end(outcomeOf(line, status != QProcess::NormalExit || (line.isEmpty() && code != 0)));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;   // a crash is reported by finished()
        Outcome o;
        o.error = tr("The program could not be started for the test transcription: %1").arg(m_process->errorString());
        end(o);
    });
    QTimer::singleShot(timeoutSeconds * 1000, m_process, [this] {
        if (m_process && m_process->state() != QProcess::NotRunning) {
            m_timedOut = true;
            m_process->kill();
        }
    });
    m_process->start(program.isEmpty() ? checkProgram() : program,
                     {QStringLiteral("--check-asr-model"), modelFile, wavFile});
}

void Check::cancel()
{
    if (m_service) {
        m_cancelled = true;
        stopService();
        finishService(QString(), true);
        return;
    }
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_cancelled = true;
        m_process->kill();
    }
}

Check::ServiceState Check::serviceState(const QString &dir, qint64 waitedMs, QString *line)
{
    const auto result = [&]() -> bool {
        QFile f(dir + QStringLiteral("/result.json"));
        if (!f.open(QIODevice::ReadOnly))
            return false;
        if (line)
            *line = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("line")).toString();
        return true;
    };
    if (result())
        return ServiceState::Result;
    QFile pidFile(dir + QStringLiteral("/pid"));
    if (!pidFile.open(QIODevice::ReadOnly))
        return waitedMs > 60000 ? ServiceState::NotStarted : ServiceState::Running;
    const qint64 pid = pidFile.readAll().trimmed().toLongLong();
    if (pid > 0 && ::kill(pid_t(pid), 0) != 0 && errno == ESRCH)
        // (a result written in the last moment is taken all the same)
        return result() ? ServiceState::Result : ServiceState::Ended;
    return ServiceState::Running;
}

void Check::pollService()
{
    m_waited += m_poll ? m_poll->interval() : 300;
    QString line;
    switch (serviceState(m_dir, m_waited, &line)) {
    case ServiceState::Running:
        return;
    case ServiceState::Result:
        stopService();
        finishService(line, line.isEmpty());
        return;
    case ServiceState::Ended:
        stopService();
        finishService(QString(), true);
        return;
    case ServiceState::NotStarted: {
        stopService();
        Outcome o;
        o.error = tr("The test transcription could not be started on this tablet (its service did not start).");
        end(o);
        return;
    }
    }
}

void Check::stopService()
{
    QFile pidFile(m_dir + QStringLiteral("/pid"));
    if (pidFile.open(QIODevice::ReadOnly)) {
        const qint64 pid = pidFile.readAll().trimmed().toLongLong();
        if (pid > 0 && pid != QCoreApplication::applicationPid())
            ::kill(pid_t(pid), SIGKILL);   // (a process of the same app: allowed)
    }
    QJniObject::callStaticMethod<void>("io/github/shelin_boop/quillbinder/ModelCheckService", "stop",
                                       "(Landroid/content/Context;)V", QNativeInterface::QAndroidApplication::context().object());
}

void Check::finishService(const QString &line, bool ended)
{
    end(outcomeOf(line, ended));
}

void Check::end(const Outcome &outcome)
{
    QProcess *p = m_process;
    m_process = nullptr;
    if (p)
        p->deleteLater();
    m_service = false;
    if (m_poll) {
        m_poll->stop();
        m_poll->deleteLater();
        m_poll = nullptr;
    }
    emit finished(outcome);
}

} // namespace transcriptionmodel

// ==================================================================== the window

TranscriptionModelWindow::TranscriptionModelWindow(ToolHost *host, QWidget *parent) : QDialog(parent), m_host(host)
{
    setObjectName(QStringLiteral("transcriptionModelWindow"));
    setWindowTitle(tr("Transcription Model"));
    auto *lay = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("Speech Transcription writes the text of a recording with one model, Whisper large-v3-turbo "
                                "(8 bit), which is downloaded in File > Options > Speech. Here you can use a model file "
                                "of your own instead: a whisper.cpp model (a .bin file) for many languages. It is checked first: "
                                "the description in the file, and a test transcription of a short recording, which the program "
                                "runs in a process of its own. This finds files that are broken, not files made to do harm: "
                                "use only model files from sources you trust. The file replaces the standard model until you press "
                                "\"Use the Standard Model\"."),
                             this);
    intro->setWordWrap(true);
    lay->addWidget(intro);
    m_inUse = new QLabel(this);
    m_inUse->setObjectName(QStringLiteral("transcriptionModelInUse"));
    m_inUse->setWordWrap(true);
    lay->addWidget(m_inUse);
    auto *row = new QHBoxLayout;
    m_choose = new QPushButton(tr("Choose Model File…"), this);
    m_choose->setObjectName(QStringLiteral("transcriptionModelChoose"));
    m_standard = new QPushButton(tr("Use the Standard Model"), this);
    m_standard->setObjectName(QStringLiteral("transcriptionModelStandard"));
    row->addWidget(m_choose);
    row->addWidget(m_standard);
    row->addStretch(1);
    lay->addLayout(row);
    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("transcriptionModelProgress"));
    m_progress->setRange(0, 0);
    m_cancel = new QPushButton(tr("Stop"), this);
    m_cancel->setObjectName(QStringLiteral("transcriptionModelCancel"));
    auto *prow = new QHBoxLayout;
    prow->addWidget(m_progress, 1);
    prow->addWidget(m_cancel);
    lay->addLayout(prow);
    m_progress->hide();
    m_cancel->hide();
    m_message = new QLabel(this);
    m_message->setObjectName(QStringLiteral("transcriptionModelMessage"));
    m_message->setWordWrap(true);
    lay->addWidget(m_message);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::close);
    lay->addWidget(box);

    m_check = new transcriptionmodel::Check(this);
    connect(m_check, &transcriptionmodel::Check::finished, this, [this](const transcriptionmodel::Outcome &o) {
        if (!m_checkModelId.isEmpty()) {
            m_host->modelUnloaded(m_checkModelId);
            m_checkModelId.clear();
        }
        m_progress->hide();
        m_cancel->hide();
        m_choose->setEnabled(true);
        m_standard->setEnabled(true);
        QString msg;
        if (o.ok) {
            const QFileInfo fi(m_candidate);
            m_host->setSetting(QString::fromLatin1(kTool), QStringLiteral("file"), fi.absoluteFilePath());
            m_host->setSetting(QString::fromLatin1(kTool), QStringLiteral("size"), fi.size());
            m_host->setSetting(QString::fromLatin1(kTool), QStringLiteral("mtime"), fi.lastModified().toMSecsSinceEpoch());
            m_host->setSetting(QString::fromLatin1(kTool), QStringLiteral("checked"), true);
            msg = tr("%1 passed the test transcription and is used now instead of the standard model.").arg(fi.fileName());
        } else {
            msg = tr("%1 is not used: %2").arg(QFileInfo(m_candidate).fileName(), o.error) + QLatin1Char(' ')
                  + tr("The model in use stays.");
        }
        m_message->setText(msg);
        showState();
        emit checkFinished(o.ok, msg);
    });
    connect(m_choose, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr("Model File"), QDir::homePath(),
                                                       tr("whisper.cpp models (*.bin);;All files (*)"));
        if (!f.isEmpty())
            chooseFile(f);
    });
    connect(m_standard, &QPushButton::clicked, this, &TranscriptionModelWindow::useStandardModel);
    connect(m_cancel, &QPushButton::clicked, this, &TranscriptionModelWindow::cancelCheck);
    showState();
}

QString TranscriptionModelWindow::message() const { return m_message->text(); }
QString TranscriptionModelWindow::inUse() const { return m_inUse->text(); }
bool TranscriptionModelWindow::isChecking() const { return m_check->isRunning(); }
void TranscriptionModelWindow::cancelCheck() { m_check->cancel(); }

void TranscriptionModelWindow::showState()
{
    const QString tool = QString::fromLatin1(kTool);
    const QString file = m_host->setting(tool, QStringLiteral("file")).toString();
    const bool checked = m_host->setting(tool, QStringLiteral("checked"), false).toBool();
    const QFileInfo fi(file);
    if (checked && fi.isFile() && fi.size() == m_host->setting(tool, QStringLiteral("size"), 0).toLongLong()
        && fi.lastModified().toMSecsSinceEpoch() == m_host->setting(tool, QStringLiteral("mtime"), 0).toLongLong())
        m_inUse->setText(tr("In use: %1 (%2), your model file. %3").arg(fi.fileName(), sizeText(fi.size()), QDir::toNativeSeparators(file)));
    else if (checked && !file.isEmpty())
        m_inUse->setText(tr("In use: the standard model (your model file %1 is no longer there or was changed).")
                             .arg(QDir::toNativeSeparators(file)));
    else
        m_inUse->setText(tr("In use: the standard model, Whisper large-v3-turbo (8 bit)."));
    m_standard->setEnabled(!m_check->isRunning() && checked);
}

void TranscriptionModelWindow::chooseFile(const QString &file)
{
    if (m_check->isRunning())
        return;
    m_candidate = file;
    const transcriptionmodel::Header h = transcriptionmodel::readHeader(file);
    if (!h.ok) {
        const QString msg = tr("%1 is not used: %2").arg(QFileInfo(file).fileName(), h.error) + QLatin1Char(' ') + tr("The model in use stays.");
        m_message->setText(msg);
        emit checkFinished(false, msg);
        return;
    }
    const QString sample = samplePath(m_host);
    if (sample.isEmpty()) {
        const QString msg = tr("The test recording of Speech Transcription is not there: switch on Speech Transcription first (Add-on Manager). "
                               "The model in use stays.");
        m_message->setText(msg);
        emit checkFinished(false, msg);
        return;
    }
    // TRANSCRIPTION-13: the program's memory rule decides first (it may unload an idle model), as for a model that is used
    const qint64 need = QFileInfo(file).size();
    m_checkModelId = QStringLiteral("transcription-model:check");
    const ModelDecision d = m_host->requestModelLoad(m_checkModelId, tr("Transcription Model"), need, QStringLiteral("ram"));
    if (!d.allowed) {
        m_checkModelId.clear();
        const QString msg = tr("%1 is not checked now: %2").arg(QFileInfo(file).fileName(),
                                                                  d.reason.isEmpty() ? tr("this computer does not have the memory for it at the moment.") : d.reason)
                            + QLatin1Char(' ') + tr("The model in use stays.");
        m_message->setText(msg);
        emit checkFinished(false, msg);
        return;
    }
    m_host->modelLoaded(m_checkModelId);   // the check process holds the model: the registry counts it until the check ends
    m_message->setText(tr("Checking %1 (%2): a test transcription runs in a process of its own. This can take a minute or more ...")
                           .arg(QFileInfo(file).fileName(), h.kind));
    m_progress->show();
    m_cancel->show();
    m_choose->setEnabled(false);
    m_standard->setEnabled(false);
    m_check->start(QString(), file, sample);
}

void TranscriptionModelWindow::useStandardModel()
{
    if (m_check->isRunning())
        return;
    m_host->setSetting(QString::fromLatin1(kTool), QStringLiteral("checked"), false);
    m_host->setSetting(QString::fromLatin1(kTool), QStringLiteral("file"), QString());
    m_message->setText(tr("The standard model is used again."));
    showState();
}

// ==================================================================== the tool

QList<Command> TranscriptionModelTool::commands() const
{
    Command c;
    c.key = QStringLiteral("transcription-model.show");
    c.text = tr("Transcription &Model…");
    // tool interface 1.9 (0.114.0): a button below the list of the AI models in the options; until then it stood in Edit > Writing Tools,
    // beside the tools, though it is a setting
    c.place = QStringLiteral("ai-models");
    c.icon = QStringLiteral("audio-input-microphone");
    c.toolTip = tr("Use a model file of your own for Speech Transcription");
    return {c};
}

void TranscriptionModelTool::run(const QString &key)
{
    if (key != QLatin1String("transcription-model.show") || !m_host)
        return;
    // it is opened from the options, a modal window: over them, or it would lie behind and take no click
    QWidget *over = QApplication::activeModalWidget();
    if (m_window && over && over != m_window && m_window->parentWidget() != over && !m_window->isChecking())
        delete m_window.data();
    if (!m_window) {
        m_window = new TranscriptionModelWindow(m_host, over ? over : m_host->window());
        m_window->setAttribute(Qt::WA_DeleteOnClose);
        m_window->setWindowModality(over ? Qt::WindowModal : Qt::NonModal);
        if (auto *owner = qobject_cast<QDialog *>(over))
            QObject::connect(owner, &QDialog::finished, m_window.data(), &QWidget::close);
    }
    m_window->show();
    m_window->raise();
    m_window->activateWindow();
}

void TranscriptionModelTool::shutdown()
{
    if (m_window)
        m_window->close();
}
