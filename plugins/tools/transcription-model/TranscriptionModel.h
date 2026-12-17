#pragma once
// Writing tool "Transcription Model" (official add-on, 0.100.0, item 140; tool interface 1.0 and later, Qt only).
//
// Speech Transcription has one model, Whisper large-v3-turbo (8 bit), which it downloads with the program's download window. This add-on
// lets the writer use another whisper.cpp model file instead: Edit > Writing Tools > Transcription Model. The file is checked before it
// counts:
//   1. its format: the description at the start of a whisper.cpp (ggml) model file, multilingual
//   2. a test transcription of a short recording (the test recording of Speech Transcription's speech/samples), run by the program in a
//      process of its own (`<program> --check-asr-model <model> <WAV>`, core/AsrCheck.h): a damaged file or one the engine cannot read
//      may bring that process down, and only that process
// What passes is kept as settings of this add-on (tools/transcription-model: file, size, checked); the file stays where it is. Speech
// Transcription uses it while this add-on is installed and switched on (its folder "transcription-model" is then among the content
// folders the program hands out, ToolHost::contentDirs) and the file is still there with that size; removed, switched off, or the file
// gone: the standard model again (downloaded if it is missing, with the program's window).
#include "tools/ToolApi.h"

#include <QDialog>
#include <QObject>
#include <QPointer>
#include <QProcess>

class QLabel;
class QTimer;
class QProgressBar;
class QPushButton;

namespace transcriptionmodel {

struct Header {
    bool ok = false;
    QString error;
    QString kind;     // "tiny", "base", "small", "medium", "large", "large-v3", "large-v3-turbo"
};
// The description at the start of a whisper.cpp model file (Qt Core only).
Header readHeader(const QString &file);

struct Outcome {
    bool ok = false;
    QString text;      // what the model wrote for the test recording
    QString error;     // why the file is refused
    bool crashed = false;   // the test process ended without an answer
};

// The limits of the check process (TRANSCRIPTION-13): address space in bytes for a model file of this size, processor seconds.
qint64 addressSpaceLimit(qint64 modelBytes);
qint64 cpuSecondsLimit(int timeoutSeconds);

// The program file that runs the check ($APPIMAGE, else this process's file).
QString checkProgram();

// Runs the test transcription in a process of the program (`program`: its path; empty: this one) and calls `done` in the thread that
// called it. One check at a time per object; cancel() stops it.
class Check : public QObject
{
    Q_OBJECT
public:
    explicit Check(QObject *parent = nullptr);
    // timeoutSeconds: the test clip is 11 seconds long, so a few minutes are plenty even on a slow processor
    void start(const QString &program, const QString &modelFile, const QString &wavFile, int timeoutSeconds = 300);
    void cancel();
    bool isRunning() const { return m_process != nullptr || m_service; }
    // Android (1.0): where the check in the program's service stands, from the files of its folder dir (core/AsrCheck.h):
    // Result (the result's line in *line), Ended (its process is gone without a result: it ended on the file), NotStarted (no
    // process id after a minute), or Running
    enum class ServiceState { Running, Result, Ended, NotStarted };
    static ServiceState serviceState(const QString &dir, qint64 waitedMs, QString *line);
signals:
    void finished(const transcriptionmodel::Outcome &outcome);

private:
    void end(const Outcome &outcome);
    // the outcome of the check's line ("OK <text>", "ERROR <reason>"; empty: no answer, the process ended on the file)
    Outcome outcomeOf(const QString &line, bool ended) const;
    QProcess *m_process = nullptr;
    bool m_cancelled = false;
    bool m_timedOut = false;
    // Android (1.0): the check in the program's service of a process of its own (ModelCheckService, core/AsrCheck.h)
    bool m_service = false;
    QString m_dir;            // the folder of the request and the result
    QTimer *m_poll = nullptr; // looks for the result and for the service's process
    qint64 m_waited = 0;      // ms since the start (a service that never starts is told)
    void pollService();
    void stopService();
    void finishService(const QString &line, bool ended);
};

} // namespace transcriptionmodel

Q_DECLARE_METATYPE(transcriptionmodel::Outcome)

class TranscriptionModelTool;

class TranscriptionModelWindow : public QDialog
{
    Q_OBJECT
public:
    TranscriptionModelWindow(qb::tools::ToolHost *host, QWidget *parent);

public slots:
    // also used by the tests
    void chooseFile(const QString &file);      // as if picked: checked now, kept when it passes
    void useStandardModel();                   // forget the file
    QString message() const;
    QString inUse() const;                     // the line "In use: ..."
    bool isChecking() const;
    void cancelCheck();

signals:
    void checkFinished(bool ok, const QString &message);

private:
    void showState();
    qb::tools::ToolHost *m_host;
    QLabel *m_inUse, *m_message;
    QPushButton *m_choose, *m_standard, *m_cancel;
    QProgressBar *m_progress;
    transcriptionmodel::Check *m_check;
    QString m_checkModelId;   // the id the registry knows the check's model under, while it runs
    QString m_candidate;
};

class TranscriptionModelTool : public QObject, public qb::tools::ToolInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QB_TOOL_IID)
    Q_INTERFACES(qb::tools::ToolInterface)
public:
    static constexpr const char *kId = "transcription-model";
    QString id() const override { return QString::fromLatin1(kId); }
    QString name() const override { return tr("Transcription Model"); }
    QString version() const override { return QStringLiteral("1.0"); }
    QList<qb::tools::Command> commands() const override;
    void setHost(qb::tools::ToolHost *host) override { m_host = host; }
    void run(const QString &key) override;
    QString optionsPage() const override { return QString(); }
    qb::tools::OptionsSection *createOptions(QWidget *) override { return nullptr; }
    void shutdown() override;
    int openWindows() const override { return m_window && m_window->isVisible() ? 1 : 0; }

private:
    qb::tools::ToolHost *m_host = nullptr;
    QPointer<TranscriptionModelWindow> m_window;
};
