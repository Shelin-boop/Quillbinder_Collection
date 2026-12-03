#pragma once
// Writing tool "Speech Transcription" (add-on, 0.61; tool interface 1.1).
//
// A button of the main toolbar starts and stops a recording; the arrow beside it chooses the
// microphone. A recording is a sound file (WAV) in a folder outside every project (File > Options >
// Speech); its text is written afterwards, when the writer presses Transcribe in the list of the
// inspector's tab "Transcriptions" (since 1.11 there is no live transcription), where the text can be
// edited and copied. Speech recognition runs on this computer only (whisper.cpp in the program's AI engine).
// There is one model: Whisper large-v3-turbo (8 bit) of the program's catalog (id kModelId), downloaded from
// whisper.cpp's model files on Hugging Face with the program's download window (File > Options > Speech, or a click on
// the struck-through Transcribe); the add-on "Transcription Model" can replace it with a model file of the writer's own,
// which the plugin finds through the settings of that add-on (providedModelFile()).
#include "SpeechApi.h"
#include "SpeechLogic.h"
#include "tools/ToolApi.h"

#include <QObject>
#include <QPointer>
#include <QWidget>

class QComboBox;
class QFileSystemWatcher;
class QLabel;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QProgressBar;
class QTimer;
class QToolButton;
class QShowEvent;
class SpeechTool;

// The inspector tab: the transcriptions, newest first, and the text of the one chosen.
class TranscriptPanel : public QWidget
{
    Q_OBJECT
public:
    TranscriptPanel(SpeechTool *tool, QWidget *parent);
    ~TranscriptPanel() override;

public slots:
    // also used by the tests (QMetaObject::invokeMethod)
    void refresh();
    bool selectTranscript(const QString &title);
    QStringList titles() const;
    QString currentFile() const { return m_file; }
    QString text() const;
    void setText(const QString &text);   // as if typed
    // false: the text could not be written (0.65.0, the audit's F01 for the transcripts); it stays open
    bool save();
    // before the text is left: saved, or else put into the emergency folder; false when neither worked
    bool saveOrKeep();
    QString emergencyFile() const { return m_emergency; }
    bool rename(const QString &title);
    bool remove(bool ask = true);
    void copyAll();
    // 1.10 (UR-11): the marked part of the text (all of it when nothing is marked) at the cursor of the text being edited:
    // one undo step. false: nothing to insert, or no text is open for editing (the status line says so)
    bool insertAtCursor();
    QString status() const;

    // from the tool while it records
    void recordingStarted(const QString &file);
    // 0.64: a recording's text is being written / is done (file: the .txt it becomes)
    void transcriptionStarted(const QString &file);
    void transcriptionFinished(const QString &file);
    int pendingCount() const;    // recordings without text in the list
    void appendPiece(const QString &added);
    void setLevel(float level);
    void setState(const QString &state);
    void setRecording(bool on);
    // 0.100.0: the model came or went (the program's download window, the add-on "Transcription Model"): Transcribe is struck
    // through while there is none
    void refreshModelState();
    void setModelCheckAlways(bool on) { m_forceModelCheck = on; }
    bool transcribeStruckThrough() const { return m_modelMissing; }
    int transcribeProgress() const;      // percent of the recording being written, -1: none

protected:
    void showEvent(QShowEvent *e) override;

private:
    void load(const QString &file);
    void updateButtons();

    SpeechTool *m_tool;
    QString m_folder;
    QString m_file;
    QString m_recordingFile;
    bool m_loading = false;
    QString m_emergency;        // the last emergency copy (0.65.0)
    int m_pending = 0;          // recordings without text (0.64)
    QListWidget *m_list;
    QPlainTextEdit *m_edit;
    QToolButton *m_record, *m_rename, *m_delete, *m_copy, *m_folderButton, *m_transcribeAll, *m_insert;
    QLabel *m_status;
    QProgressBar *m_level, *m_transProgress;
    QPushButton *m_transCancel;
    QTimer *m_modelTimer;
    bool m_probing = false;           // a look at the model file is under way in a thread (TRANSCRIPTION-14)
    bool m_modelMissing = false;
    bool m_forceModelCheck = false;   // tests: the panel is not shown in an offscreen run
    int m_percent = -1;
    QTimer *m_saveTimer;
    QFileSystemWatcher *m_watch;
};

class SpeechTool : public QObject, public qb::tools::ToolInterface, public qb::tools::ToolExtension, public qb::tools::ToolModels
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QB_TOOL_IID)
    Q_INTERFACES(qb::tools::ToolInterface qb::tools::ToolExtension qb::tools::ToolModels)
public:
    static constexpr const char *kId = "speech-transcription";
    QString id() const override { return QString::fromLatin1(kId); }
    QString name() const override { return tr("Speech Transcription"); }
    QString version() const override { return QStringLiteral("1.11"); } // 1.1 (0.64): Record only; 1.10 (0.99.0): the program's AI engine; 1.11 (0.100.0): recording only, one model
    QList<qb::tools::Command> commands() const override;
    void setHost(qb::tools::ToolHost *host) override;
    void run(const QString &key) override;
    QString optionsPage() const override;
    qb::tools::OptionsSection *createOptions(QWidget *parent) override;
    void shutdown() override;
    int openWindows() const override { return 0; }
    // 1.1
    QList<qb::tools::InspectorTab> inspectorTabs() const override;
    QWidget *createInspectorTab(const QString &key, QWidget *parent) override;
    QList<qb::tools::ToolbarButton> toolbarButtons() const override;
    QMenu *commandMenu(const QString &commandKey) override;
    QString optionsTitle() const override { return tr("Speech"); }
    QString optionsIcon() const override { return QStringLiteral("audio-input-microphone"); }

    // ---- for the panel and the options
    qb::tools::ToolHost *host() const { return m_host; }
    // ToolModels (1.3, 0.99.0): the program's rule asks to unload the model (the add-on has no timer of its own any more)
    bool unloadModel(const QString &id) override;
    QVariant setting(const QString &key, const QVariant &def = QVariant()) const;
    void setSetting(const QString &key, const QVariant &value);
    QString folder() const;                 // the transcriptions
    // The model in use: the one an installed, enabled add-on provides (providedModelFile()), else the catalog's kModelId when it is
    // downloaded; empty: none (Transcribe is struck through)
    Q_INVOKABLE QString installedModelFile() const;
    Q_INVOKABLE QString catalogModelFile() const;       // the model kModelId of the program's catalog, when it is downloaded
    // 0.100.0 (item 140): a model the add-on "Transcription Model" provides: that add-on is installed and switched on, and the
    // file it checked is still there with its size. Empty otherwise.
    Q_INVOKABLE QString providedModelFile() const;
    Q_INVOKABLE QString installedModelId() const;       // kModelId, or "file" for a provided model
    Q_INVOKABLE bool modelMissing() const { return installedModelFile().isEmpty(); }
    // TRANSCRIPTION-14: the panel asks without touching the model file in the window's thread. probeModel() reads only settings
    // (and the catalog's path on the program's own disk); probeMissing() does the file access and runs in a thread of its own.
    struct ModelProbe {
        bool provided = false;      // the add-on "Transcription Model" is on and has a checked file
        QString file;
        qint64 size = 0, mtime = 0; // as they were when it was checked
        QString catalog;            // the catalog model's file ("" when it is not downloaded)
    };
    ModelProbe probeModel() const;
    static bool probeMissing(const ModelProbe &probe);
    // The program's download window of the models of "asr" with the model chosen (an older program: the options)
    void showModelWindow();
    QString speechDir() const;              // the add-on's speech/ folder (engine, libraries, sample)
    QString samplePath() const;             // the test recording (samples/jfk.wav)
    speech::EngineSettings engineSettings() const;
    // The engine, loaded on first use; null with *error when it cannot be loaded.
    speech::EngineInterface *engine(QString *error = nullptr);
    TranscriptPanel *panel() const { return m_panel; }

    static constexpr const char *kModelId = "whisper-large-v3-turbo-q8";   // the program's catalog
    static constexpr const char *kProviderId = "transcription-model";      // the add-on that may provide a model

public slots:
    // also used by the tests
    void toggleRecording();
    bool startRecording(const QString &wavFile = QString());   // a WAV file instead of the microphone (tests)
    void stopRecording();
    // The text of a recording is written later with Transcribe (one recording or all of them); it shows its progress and
    // cancelTranscription() stops it (the recording keeps its Transcribe button)
    bool transcribeRecording(const QString &wavFile);
    int transcribeAll();
    void cancelTranscription();
    bool isTranscribingRecording() const;
    QStringList queuedRecordings() const { return m_queue; }
    void forgetQueued(const QString &wavFile) { m_queue.removeAll(wavFile); }   // renamed or deleted while it waited
    bool isBusy() const;
    bool isRecording() const;
    QString lastError() const { return m_lastError; }
    QString recordingFile() const { return m_recFile; }

signals:
    void recordingChanged(bool on);
    void aiChanged();   // 1.10: the AI panel says that the engine or a model was installed or removed

private:
    void fillMenu();
    void onText(const QString &text, bool newParagraph);
    void onState(const QString &state);
    void updateCommand();
    bool startRecordOnly(const QString &wavFile);
    void finishRecordingText();
    void startNextQueued();             // TRANSCRIPTION-15: the next waiting recording that can start
    bool refuseRecording();             // TRANSCRIPTION-4: a transcription runs; says so
    void migrateSettings();
    bool hostSupported() const;   // the program's tool interface is 1.4 or later (0.100.0)

    qb::tools::ToolHost *m_host = nullptr;
    QPointer<TranscriptPanel> m_panel;
    QMenu *m_menu = nullptr;
    speech::EngineInterface *m_engine = nullptr;
    QString m_engineError;
    QString m_recFile;
    QString m_tail;            // the end of the file being written (to join the next piece)
    QString m_transcribingWav; // the recording whose text is being written (0.64)
    bool m_transcribeStopped = false;
    bool m_runFailed = false;  // TRANSCRIPTION-3: a piece or the model failed, or the text could not be written: the run is not complete
    QString m_runError;
    QStringList m_queue;       // recordings waiting for Transcribe
    QString m_lastError;
};
