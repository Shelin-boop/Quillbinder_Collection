// The engine of the add-on "Speech Transcription" (libqb-speech-impl.so): the microphone
// through Qt Multimedia, pieces between pauses (SpeechLogic), and the recognition through the program's AI engine (tool
// interface 1.3: ToolHost::aiEngine, aiPickDevice and the registry of loaded models; 1.10 of the add-on has no whisper.cpp of
// its own) in a thread of its own. Loaded by the writing tool (libqb-speech.so) when it is first needed; see SpeechApi.h.
#include "../SpeechApi.h"
#include "core/TestSwitches.h"
#include "core/Timing.h"
#include "../SpeechLogic.h"
#include "core/AudioBackend.h"
#include "core/WavRead.h"
#include "tools/QbAi.h"
#include "tools/ToolApi.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSource>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMediaDevices>
#include <QMutex>
#include <QPermissions>
#include <QPointer>
#include <QThread>
#include <QTime>
#include <QTimer>
#include <QtEndian>

#include <atomic>
#include <cmath>
#include <cstring>

Q_DECLARE_METATYPE(speech::EngineSettings)

namespace {

using speech::EngineSettings;

// A path as the AI engine takes it: on Windows it reads char paths as UTF-8 (a folder with letters such as "ue" in the
// writer's name); elsewhere the file system's encoding.
QByteArray pathBytes(const QString &path)
{
#ifdef Q_OS_WIN
    return QDir::toNativeSeparators(path).toUtf8();
#else
    return QFile::encodeName(path);
#endif
}

// a WAV file (PCM 8/16/24/32 bit or float) as 16 kHz mono: the checked reader of core/WavRead.h (TRANSCRIPTION-6)
bool readWav(const QString &file, QVector<float> *out, QString *error, const std::atomic<bool> *cancel = nullptr)
{
    return qb::wav::readMono16k(file, out, error, cancel);
}

// The model loaded in the program's AI engine. One per add-on: the live pieces, the model check and the speed test
// share it. Its mutex is held while it is loaded or used; the program's request to unload (the main thread) only tries
// the mutex, so that it never waits for a job that waits for the program.
class Holder
{
public:
    QMutex mutex;
    qb::tools::ToolHost *host = nullptr;
    std::atomic<bool> cancel{false};   // TRANSCRIPTION-12: the model's callback and the worker look at it
    std::atomic<int> runId{0};         // the run the worker's jobs belong to: what a cancelled run left behind is dropped
    // 0.100.0 (STF4): what the work thread does now (a fixed text), named by the window thread's watch when it was late (QB_TIMING)
    std::atomic<const char *> step{"waiting"};

    static QString registryId(const EngineSettings &s)
    {
        return QStringLiteral("speech-transcription:") + (s.modelId.isEmpty() ? QStringLiteral("file") : s.modelId);
    }
    bool loaded() const { return m_model != nullptr; }
    QString loadedId() const { return m_id; }
    // version 2 of the engine's interface (beam search, no-speech limit, language detection) when the installed package has it,
    // else version 1 ("Careful" then does nothing)
    const qbai_api *engineApi() const
    {
        if (!host)
            return nullptr;
        // the newest the program knows, then the older ones an older engine package still serves (3, 2, 1)
        for (int v = QBAI_API_VERSION; v >= 1; --v)
            if (const qbai_api *api = host->aiEngine(v))
                return api;
        return nullptr;
    }
    QString engineVersion() const
    {
        const qbai_api *api = engineApi();
        return api && api->engine_version ? QString::fromUtf8(api->engine_version()) : QString();
    }

    // The mutex is held. Loads the model for these settings (or keeps the one that is loaded).
    bool ensure(const EngineSettings &s, QString *error)
    {
        const QString id = registryId(s);
        // 0.100.0 (STF4): with QB_TIMING, a line with the time of each step of a load ("registry" are the calls that wait for the
        // window's thread: their own lines say how long the window thread worked on them)
        qb::timing::Laps laps;
        // the file's size and time count too: a model checked under a name that an earlier file had is another model
        step = "looking at the model file";
        const QFileInfo info(s.modelFile);
        const QString stamp = QStringLiteral("%1/%2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
        if (m_model && m_file == s.modelFile && m_stamp == stamp && m_device == s.device && m_id == id) {
            step = "registry: model used";
            host->modelUsed(id);
            return true;
        }
        struct PrintAtEnd {
            qb::timing::Laps &laps;
            ~PrintAtEnd() { laps.print("speech model load (work thread)"); }
        } printAtEnd{laps};
        laps.lap("model file");
        step = "unloading the model before";
        drop(true);
        laps.lap("unload before");
        auto fail = [&](const QString &e) {
            if (error)
                *error = e;
            return false;
        };
        step = "AI engine library";
        const qbai_api *api = engineApi();
        laps.lap("engine library");
        if (!api)
            return fail(QObject::tr("The AI engine is not installed (or could not be loaded). Install it under File > "
                                    "Options > Speech."));
        step = "model memory";
        const QByteArray path = pathBytes(s.modelFile);
        qint64 bytes = api->model_memory ? api->model_memory(QBAI_ASR_WHISPER, path.constData(), nullptr, 0) : 0;
        if (bytes <= 0)
            bytes = QFileInfo(s.modelFile).size();
        laps.lap("model memory");
        step = "devices";
        QString where;
        const int device = host->aiPickDevice(s.device, bytes, &where);
        laps.lap("devices");
        if (device < 0)
            return fail(QObject::tr("The AI engine is not installed (or could not be loaded). Install it under File > "
                                    "Options > Speech."));
        step = "registry: message";
        host->modelMessage(true);
        laps.lap("registry message");
        step = "registry: request";
        const qb::tools::ModelDecision d = host->requestModelLoad(id, QObject::tr("Speech Transcription"), bytes, where);
        laps.lap("registry request");
        if (!d.allowed) {
            host->modelMessage(false);
            return fail(d.reason.isEmpty() ? QObject::tr("The model was not loaded: the memory is needed elsewhere.") : d.reason);
        }
        qbai_load_params lp;
        memset(&lp, 0, sizeof lp);
        lp.size = sizeof lp;
        lp.kind = QBAI_ASR_WHISPER;
        lp.model_path = path.constData();
        lp.device = device;
        lp.threads = host->aiThreads();
        step = "loading the model";
        qbai_model *m = api->load(&lp);
        laps.lap("load");
        step = "registry: loaded";
        if (!m) {
            const QString detail = QString::fromUtf8(api->last_error ? api->last_error() : "");
            host->modelUnloaded(id);
            host->modelMessage(false);
            return fail((device > 0 ? QObject::tr("The model could not be loaded onto the graphics card. Choose the processor "
                                                  "under Options > Speech > Processing.")
                                    : QObject::tr("The model could not be loaded (damaged file, or not enough memory)."))
                        + (detail.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(detail)));
        }
        host->modelLoaded(id);
        host->modelMessage(false);
        laps.lap("registry loaded");
        m_api = api;
        m_model = m;
        m_file = s.modelFile;
        m_stamp = stamp;
        m_device = s.device;
        m_id = id;
        return true;
    }

    // The mutex is held. tell: the registry is told (not when the program itself asked for the unload).
    bool drop(bool tell)
    {
        if (!m_model)
            return false;
        if (tell)
            host->modelMessage(true);
        m_api->unload(m_model);
        m_model = nullptr;
        if (tell) {
            host->modelUnloaded(m_id);
            host->modelMessage(false);
        }
        m_file.clear();
        m_id.clear();
        return true;
    }

    // One run of the model over a piece. `language` empty: the engine finds the language.
    QString run(const EngineSettings &s, const QVector<float> &audio, const QString &language, bool translate,
                const QString &context, QString *error)
    {
        if (!m_model)
            return QString();
        host->modelUsed(m_id);
        QString prompt = s.hint.simplified();
        if (s.useContext && !context.isEmpty())
            prompt = (prompt.isEmpty() ? QString() : prompt + QLatin1Char(' ')) + context.right(200);
        const QByteArray lang = language.isEmpty() ? QByteArrayLiteral("auto") : language.toLatin1();
        const QByteArray promptBytes = prompt.toUtf8();
        qbai_transcribe_params tp;
        memset(&tp, 0, sizeof tp);
        tp.size = m_api->version >= 2 ? int(sizeof tp) : int(QBAI_TRANSCRIBE_V1_SIZE);
        if (m_api->version >= 2) {
            tp.beam_size = s.careful ? 5 : 0;
            tp.no_speech_max = s.silenceGuard ? 0.6f : 0.f;   // whisper invents text for stretches without speech
            tp.suppress_nst = s.silenceGuard ? 1 : 0;
            tp.no_timestamps = 1;
            tp.no_context = 1;
        }
        tp.cancel = [](void *user) -> int { return static_cast<Holder *>(user)->cancel.load() ? 1 : 0; };
        tp.user = this;
        tp.language = lang.constData();
        tp.translate = translate ? 1 : 0;
        tp.prompt = promptBytes.isEmpty() ? nullptr : promptBytes.constData();
        char *text = nullptr;
        const int rc = m_api->transcribe(m_model, audio.constData(), audio.size(), &tp, &text);
        QString out = text ? QString::fromUtf8(text) : QString();
        if (text)
            m_api->free_text(text);
        if (rc == QBAI_CANCELLED || cancel.load())
            return QString();   // not an error: the writer stopped it
        if (rc != QBAI_OK) {
            if (error)
                *error = QObject::tr("The AI engine could not transcribe a piece.");
            return QString();
        }
        return speech::cleanText(out, s.silenceGuard);
    }

    // The probabilities of the two languages for a piece (version 2 of the interface); false when the engine cannot say.
    bool detect(const QVector<float> &audio, const QString &a, const QString &b, float *pa, float *pb)
    {
        if (!m_model || m_api->version < 2 || !m_api->detect_language)
            return false;
        const QByteArray ca = a.toLatin1(), cb = b.toLatin1();
        const char *codes[2] = {ca.constData(), cb.constData()};
        float probs[2] = {0.f, 0.f};
        if (m_api->detect_language(m_model, audio.constData(), audio.size(), codes, 2, probs) != QBAI_OK)
            return false;
        *pa = probs[0];
        *pb = probs[1];
        return true;
    }

private:
    const qbai_api *m_api = nullptr;
    qbai_model *m_model = nullptr;
    QString m_file, m_stamp, m_device, m_id;
};

// ------------------------------------------------------------------ the thread with the model

class Worker : public QObject
{
    Q_OBJECT
public:
    explicit Worker(Holder *holder) : m_h(holder) {}

public slots:
    // TRANSCRIPTION-6: the recording is read and turned into 16 kHz mono here, not in the window's thread
    void loadWav(const QString &file, int run)
    {
        QVector<float> audio;
        QString error;
        if (run != m_h->runId.load() || m_h->cancel.load()) {
            emit wavLoaded(audio, QString(), run);   // cancelled before it began
            return;
        }
        m_h->step = "reading the recording";
        if (const int ms = QB_TEST_ENV("QB_SPEECH_READ_MS").toInt())   // tests: a slow drive
            QThread::msleep(ms);
        if (!readWav(file, &audio, &error, &m_h->cancel))
            audio.clear();
        m_h->step = "waiting";
        emit wavLoaded(audio, audio.isEmpty() ? error : QString(), run);
    }

    void prepare(const speech::EngineSettings &s, int run)
    {
        m_s = s;
        m_run = run;
        m_pieces = 0;
        // tests: QB_SPEECH_FAKE writes "Piece <n> (<seconds> s)" for each piece instead of running
        // the model (the pieces, the queue and the file can be checked without a real model)
        if (QB_TEST_ENV_SET("QB_SPEECH_FAKE")) {
            m_fake = true;
            emit ready(run);
            return;
        }
        m_fake = false;
        emit state(QStringLiteral("loading"));
        // 0.100.0 (STF4): whether the model can translate comes from its file's header, read here and not in the window's thread
        // (the file may be slow to answer)
        m_h->step = "reading the model's header";
        const speech::ModelHeader header = speech::readModelHeader(s.modelFile);
        m_s.modelTranslates = !header.ok || header.translates();
        if (const int ms = QB_TEST_ENV("QB_SPEECH_LOAD_MS").toInt())   // tests: a model that takes long to load
            QThread::msleep(ms);
        QString error;
        {
            m_h->step = "waiting for the model's lock";
            QMutexLocker l(&m_h->mutex);
            const bool ok = m_h->ensure(s, &error);
            m_h->step = "waiting";
            if (!ok) {
                emit failed(error, run);
                return;
            }
        }
        m_context.clear();
        emit ready(run);
    }

    void process(const QVector<float> &audio, bool newParagraph, int run)
    {
        ++m_pieces;
        if (m_h->cancel.load() || run != m_h->runId.load()) {   // cancelled: the pieces still waiting are skipped
            emit done(QString(), newParagraph, run);
            return;
        }
        if (m_fake) {
            QThread::msleep(50);
            emit done(QStringLiteral("Piece %1 (%2 s)").arg(m_pieces).arg(audio.size() / 16000.0, 0, 'f', 1), newParagraph, run);
            return;
        }
        m_h->step = "transcribing a piece";
        struct StepAtEnd {
            Holder *h;
            ~StepAtEnd() { h->step = "waiting"; }
        } stepAtEnd{m_h};
        QMutexLocker l(&m_h->mutex);
        if (!m_h->loaded()) {
            emit failed(QObject::tr("The model is not loaded any more; this piece was not written."), run);
            emit done(QString(), newParagraph, run);
            return;
        }
        const bool translate = speech::canTranslate(m_s.mainLanguage, m_s.fallbackLanguage, m_s.modelTranslates);
        const bool two = !m_s.fallbackLanguage.isEmpty() && m_s.fallbackLanguage != m_s.mainLanguage;
        // Into English: the main language as the spoken one, and the model translates (one run per piece). Two languages
        // without a translation: the engine finds the language of each piece (it cannot be limited to the two).
        // As 1.9: into English, the main language is the spoken one (the model translates); otherwise, for "keep the original" and
        // for Careful, the language of each piece is found first among the two (the engine's detect_language, interface 2)
        QString language = m_s.mainLanguage;
        bool spokenOther = false;
        if (two && (!translate || m_s.keepOriginal || m_s.careful)) {
            float pa = 0, pb = 0;
            if (m_h->detect(audio, m_s.mainLanguage, m_s.fallbackLanguage, &pa, &pb)) {
                const speech::LanguageChoice c = speech::chooseLanguage(m_s.mainLanguage, m_s.fallbackLanguage, pa, pb, m_s.modelTranslates);
                language = c.language;
                spokenOther = language != m_s.mainLanguage;
            } else if (!translate) {
                language.clear();   // an engine without language detection: it finds the language among all it knows
            }
        }
        QString error;
        QString text = m_h->run(m_s, audio, language, translate, m_context, &error);
        if (!error.isEmpty())
            emit failed(error, run);   // the piece's text is missing: the run does not count as complete
        if (translate && spokenOther && m_s.keepOriginal && !text.isEmpty()) {
            const QString original = m_h->run(m_s, audio, language, false, QString(), nullptr);
            if (!original.isEmpty() && original != text)
                text += QStringLiteral(" [%1: %2]").arg(language, original);
        }
        if (!text.isEmpty())
            m_context += QLatin1Char(' ') + text;
        emit done(text, newParagraph, run);
    }

signals:
    void state(const QString &s);
    void ready(int run);
    void failed(const QString &message, int run);
    void done(const QString &text, bool newParagraph, int run);
    void wavLoaded(const QVector<float> &audio, const QString &error, int run);

private:
    Holder *m_h;
    speech::EngineSettings m_s;
    QString m_context;
    int m_pieces = 0;
    int m_run = 0;
    bool m_fake = false;
};

// ------------------------------------------------------------------ the engine

// Record only (0.64) in a thread of its own (F1, found by the tablet case A-S01): the microphone, or for the tests a WAV file
// in real time, into a WAV file. Android's Qt stops the window's thread while the app is away (the screen off, another app in
// front), even while the recording's foreground service runs: a recording read there missed that time, and after 8 s without
// sound it ended as a lost microphone. The engine starts and ends the recorder with blocking calls, so a recording's file is
// complete when stop() returns; what the recorder notices by itself (the file's end, a full disk, a lost microphone) comes
// back as ended().
class Recorder : public QObject
{
    Q_OBJECT
public:
    // in the recorder's thread; fileAudio empty: the microphone `device`
    bool begin(const QString &recordFile, const QAudioDevice &device, const QVector<float> &fileAudio, int feedMs, QString *error)
    {
        if (!m_feed) {
            m_feed = new QTimer(this);
            connect(m_feed, &QTimer::timeout, this, &Recorder::feedFromFile);
            // TRANSCRIPTION-11: a microphone that stopped delivering sound (headset gone, audio server restarted) is noticed
            m_mic = new QTimer(this);
            m_mic->setInterval(1000);
            connect(m_mic, &QTimer::timeout, this, &Recorder::checkMicrophone);
        }
        m_writer.reset(new speech::WavWriter);
        if (!m_writer->open(recordFile, error)) {
            m_writer.reset();
            return false;
        }
        m_levelClock.start();
        if (!fileAudio.isEmpty()) {
            m_fileAudio = fileAudio;
            m_filePos = 0;
            m_feed->setInterval(feedMs);
            m_feed->start();
            return true;
        }
        QAudioFormat f;
        f.setSampleRate(16000);
        f.setChannelCount(1);
        f.setSampleFormat(QAudioFormat::Float);
        if (!device.isFormatSupported(f))
            f = device.preferredFormat();
        m_format = f;
        m_source = new QAudioSource(device, f, this);
        m_source->setBufferSize(f.bytesForDuration(200000));
        m_io = m_source->start();
        if (!m_io || m_source->error() != QAudio::NoError) {
            if (error)
                *error = QCoreApplication::translate("Engine", "The microphone \"%1\" could not be opened.").arg(device.description());
            stopAudio();
            m_writer->close();
            m_writer.reset();
            QFile::remove(recordFile);
            return false;
        }
        connect(m_io, &QIODevice::readyRead, this, &Recorder::readAudio);
        connect(m_source, &QAudioSource::stateChanged, this, [this](QAudio::State st) {
            if (st == QAudio::StoppedState && m_source && m_source->error() != QAudio::NoError)
                microphoneLost();
        });
        m_lastSound.start();
        m_mic->start();
        return true;
    }

    // in the recorder's thread: the recording ends; its file is complete when this returns
    void end()
    {
        stopAudio();
        if (m_feed)
            m_feed->stop();
        m_fileAudio.clear();
        m_filePos = 0;
        if (m_writer) {
            m_writer->close();
            m_writer.reset();
        }
    }

signals:
    void level(float value);
    // the recording ended by itself (the file at its end, a full disk, a lost microphone); its file is complete. note: what the
    // writer is told ("" at a file's end)
    void ended(const QString &note);

private:
    void finishWith(const QString &note)
    {
        end();
        emit ended(note);
    }

    void feed(const QVector<float> &mono)
    {
        if (!m_writer)
            return;
        if (!m_writer->write(mono.constData(), int(mono.size()))) {
            // TRANSCRIPTION-5: the disk is full or the drive is gone: the recording ends here and says so
            const double seconds = m_writer->samples() / 16000.0;
            const QString file = QDir::toNativeSeparators(QFileInfo(m_writer->file()).absolutePath());
            const QString why = m_writer->errorString();
            finishWith(QCoreApplication::translate("Engine", "The recording could not be written to %1: %2. What was recorded up to %3 s is kept.")
                           .arg(file, why, QString::number(seconds, 'f', 0)));
            return;
        }
        if (m_levelClock.isValid() && m_levelClock.elapsed() >= 50 && !mono.isEmpty()) {
            m_levelClock.restart();
            double sum = 0;
            for (float v : mono)
                sum += double(v) * v;
            const float db = 20.f * std::log10(float(std::sqrt(sum / mono.size())) + 1e-9f);
            emit level(qBound(0.f, (db + 60.f) / 60.f, 1.f));
        }
    }

    void feedFromFile()
    {
        const int step = 1600; // 100 ms
        if (m_filePos >= m_fileAudio.size()) {
            finishWith(QString());
            return;
        }
        const int n = int(qMin<qsizetype>(step, m_fileAudio.size() - m_filePos));
        feed(QVector<float>(m_fileAudio.constData() + m_filePos, m_fileAudio.constData() + m_filePos + n));
        m_filePos += n;
    }

    void readAudio()
    {
        if (!m_io)
            return;
        const QByteArray d = m_io->readAll();
        m_lastSound.restart();
        const int bpf = m_format.bytesPerFrame();
        if (bpf <= 0)
            return;
        const int frames = int(d.size()) / bpf;
        const int ch = m_format.channelCount();
        QVector<float> inter(frames * ch);
        const char *p = d.constData();
        for (int i = 0; i < frames * ch; ++i)
            inter[i] = m_format.normalizedSampleValue(p + i * m_format.bytesPerSample());
        feed(speech::toMono16k(inter.constData(), frames, ch, m_format.sampleRate()));
    }

    void checkMicrophone()
    {
        if (m_source && m_lastSound.isValid() && m_lastSound.elapsed() > 8000)
            microphoneLost();
    }

    // TRANSCRIPTION-11: the microphone is gone: what was recorded is kept (the file's header is complete), the writer is told
    void microphoneLost()
    {
        if (!m_source || !m_writer)
            return;
        const QString at = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
        finishWith(QCoreApplication::translate("Engine", "The microphone stopped delivering sound at %1; what was recorded up to there is kept.").arg(at));
    }

    void stopAudio()
    {
        if (m_mic)
            m_mic->stop();
        if (m_source) {
            m_source->stop();
            m_source->deleteLater();
        }
        m_source = nullptr;
        m_io = nullptr;
    }

    QScopedPointer<speech::WavWriter> m_writer;
    QAudioSource *m_source = nullptr;
    QIODevice *m_io = nullptr;
    QAudioFormat m_format;
    QVector<float> m_fileAudio;
    qsizetype m_filePos = 0;
    QTimer *m_feed = nullptr;
    QTimer *m_mic = nullptr;
    QElapsedTimer m_levelClock;
    QElapsedTimer m_lastSound;
};

class Engine : public QObject, public speech::EngineInterface
{
    Q_OBJECT
public:
    Engine()
    {
        qRegisterMetaType<speech::EngineSettings>("speech::EngineSettings");
        qRegisterMetaType<QVector<float>>("QVector<float>");
        m_worker = new Worker(&m_holder);
        m_worker->moveToThread(&m_thread);
        connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
        connect(m_worker, &Worker::state, this, [this](const QString &s) { report(s); });
        connect(m_worker, &Worker::failed, this, [this](const QString &m, int run) {
            if (!m_busy || run != m_run)
                return;   // a run that was cancelled or is over
            if (onError)
                onError(m);
            if (!m_modelReady)
                abortRun();   // the model never came: nothing more to do
        });
        connect(m_worker, &Worker::wavLoaded, this, [this](const QVector<float> &audio, const QString &error, int run) {
            if (!m_busy || run != m_run || !m_fileLoading)
                return;   // the run was cancelled while the file was read
            m_fileLoading = false;
            if (audio.isEmpty()) {
                if (onError)
                    onError(error.isEmpty() ? tr("The recording could not be read.") : error);
                abortRun();
                return;
            }
            m_fileAudio = audio;
            m_filePos = 0;
            m_feedTimer.start();
        });
        connect(m_worker, &Worker::ready, this, [this](int run) {
            if (!m_busy || run != m_run)
                return;
            if (m_runClock.isValid())
                qb::timing::print(QStringLiteral("speech model ready %1 ms: after the start of the run").arg(m_runClock.elapsed()));
            m_modelReady = true;
            report(m_recording ? activeState() : QStringLiteral("transcribing %1").arg(m_waiting));
        });
        connect(m_worker, &Worker::done, this, [this](const QString &text, bool paragraph, int run) {
            if (run == m_run)   // (a piece of a cancelled run is not counted: its run was ended at once)
                pieceDone(text, paragraph);
        });
        m_thread.setObjectName(QStringLiteral("speech-transcription"));
        m_thread.start();
        // record only: its own thread (Recorder)
        m_recorder = new Recorder;
        m_recorder->moveToThread(&m_recThread);
        connect(&m_recThread, &QThread::finished, m_recorder, &QObject::deleteLater);
        connect(m_recorder, &Recorder::level, this, [this](float value) {
            if (onLevel && m_recordOnly)
                onLevel(value);
        });
        connect(m_recorder, &Recorder::ended, this, [this](const QString &note) {
            if (!m_recordOnly)
                return;   // (ended by stop() or cancel() meanwhile)
            closeRecordOnly();
            if (!note.isEmpty() && onError)
                onError(note);
        });
        m_recThread.setObjectName(QStringLiteral("speech-recorder"));
        m_recThread.start();
        m_feedTimer.setInterval(100);
        connect(&m_feedTimer, &QTimer::timeout, this, &Engine::feedFromFile);
        // TRANSCRIPTION-11: a microphone that stopped delivering sound (headset gone, audio server restarted) is noticed
        m_micTimer.setInterval(1000);
        connect(&m_micTimer, &QTimer::timeout, this, &Engine::checkMicrophone);
        // 0.100.0 (STF4), QB_TIMING only: while a run is busy, a short timer of the window's thread notices when that thread was
        // held up, and the line names what the work thread was doing then
        m_watch.setInterval(kWatchMs);
        connect(&m_watch, &QTimer::timeout, this, [this] {
            const qint64 late = m_watchClock.restart() - kWatchMs;
            if (late >= kLateMs)
                qb::timing::print(QStringLiteral("speech window thread late %1 ms: %2 s into the run, work thread: %3")
                                      .arg(late)
                                      .arg(m_runClock.elapsed() / 1000.0, 0, 'f', 1)
                                      .arg(QLatin1String(m_holder.step.load())));
        });
    }

    ~Engine() override
    {
        m_holder.cancel = true;   // the model's call returns at once, so that the thread can end
        stopAudio();
        if (m_recordOnly)
            QMetaObject::invokeMethod(m_recorder, [r = m_recorder] { r->end(); }, Qt::BlockingQueuedConnection);
        m_recordOnly = false;
        m_recThread.quit();
        m_recThread.wait();
        setKeep(false);
        m_thread.quit();
        // (STF4c) a job of the worker may be inside the program's model registry: a call that waits for the window's thread
        // (served here), or a wait for an unload, which the program's shutdown ends (ModelMemory::shutdown runs before the tools
        // shut down); a plain wait could hang the close
        while (!m_thread.wait(10))
            if (QCoreApplication::instance())
                QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        QMutexLocker l(&m_holder.mutex);
        m_holder.drop(false);
    }

    void setHost(qb::tools::ToolHost *host) override
    {
        m_holder.host = host;
        m_host = host;
        // the worker's computations start from its thread and inherit its priority (tool interface 1.3)
        QMetaObject::invokeMethod(m_worker, [host] { host->lowerThreadPriority(); }, Qt::QueuedConnection);
    }

    QList<speech::AudioInput> audioInputs() override
    {
        QList<speech::AudioInput> out;
        const QAudioDevice def = QMediaDevices::defaultAudioInput();
        for (const QAudioDevice &d : QMediaDevices::audioInputs())
            out << speech::AudioInput{d.id(), d.description(), d.id() == def.id()};
        return out;
    }

    speech::TestResult transcribeFile(const QString &wavFile, const EngineSettings &s, bool translate) override
    {
        speech::TestResult r;
        QVector<float> audio;
        if (!readWav(wavFile, &audio, &r.error))
            return r;
        r.audioSeconds = audio.size() / 16000.0;
        QElapsedTimer t;
        t.start();
        QMutexLocker l(&m_holder.mutex);
        if (!m_holder.ensure(s, &r.error))
            return r;
        r.loadSeconds = t.elapsed() / 1000.0;
        r.modelType = QStringLiteral("whisper");
        t.restart();
        r.text = m_holder.run(s, audio, translate ? QString() : QStringLiteral("en"), translate, QString(), &r.error);
        r.seconds = t.elapsed() / 1000.0;
        r.ok = r.error.isEmpty();
        return r;
    }

    bool start(const EngineSettings &s, QString *error, const QString &wavFile) override
    {
        if (m_busy) {
            if (error)
                *error = tr("A transcription is still running.");
            return false;
        }
        if (s.recordOnly)
            return startRecordOnly(s, error, wavFile);
        if (!QFileInfo::exists(s.modelFile)) {
            if (error)
                *error = tr("No model is installed.");
            return false;
        }
        m_s = s;
        m_holder.cancel = false;
        m_run = ++m_holder.runId;   // what the worker still holds of an earlier, cancelled run is dropped
        m_fileLoading = false;
        speech::Segmenter::Params sp;
        sp.sensitivity = s.sensitivity;
        sp.pauseMs = s.pauseMs;
        sp.paragraphMs = s.paragraphMs;
        m_seg.reset(new speech::Segmenter(sp));
        m_waiting = 0;
        m_modelReady = false;
        m_levelClock.start();
        if (!wavFile.isEmpty()) {
            if (!QFileInfo::exists(wavFile)) {
                if (error)
                    *error = tr("%1 cannot be read.").arg(wavFile);
                return false;
            }
            // TRANSCRIPTION-6: the worker reads the file and turns it into 16 kHz mono; the timer starts when it is there
            m_fileAudio.clear();
            m_filePos = 0;
            m_fileLoading = true;
            // a recording transcribed later: as fast as the model takes the pieces (feedFromFile
            // waits while pieces are queued); tests: faster than real time
            m_fileFast = s.fileAsFast;
            m_feedTimer.setInterval(s.fileAsFast ? 0 : QB_TEST_ENV_SET("QB_SPEECH_FAST") ? 5 : 100);
            QMetaObject::invokeMethod(m_worker, "loadWav", Qt::QueuedConnection, Q_ARG(QString, wavFile), Q_ARG(int, m_run));
        } else if (!startAudio(s.audioInput, error)) {
            return false;
        }
        m_recording = true;
        setKeep(true, !wavFile.isEmpty());
        m_busy = true;
        watchStart();
        QMetaObject::invokeMethod(m_worker, "prepare", Qt::QueuedConnection, Q_ARG(speech::EngineSettings, s), Q_ARG(int, m_run));
        return true;
    }

    void cancel() override
    {
        if (!m_busy)
            return;
        m_holder.cancel = true;
        stopAudio();
        m_feedTimer.stop();
        m_recording = false;
        setKeep(false);
        m_seg.reset();   // what is buffered is not sent to the model
        if (m_recordOnly) {
            QMetaObject::invokeMethod(m_recorder, [r = m_recorder] { r->end(); }, Qt::BlockingQueuedConnection);
            m_recordOnly = false;
        }
        // TRANSCRIPTION-12: the run ends now, whatever the worker is still doing (loading the model, reading the file, a
        // piece in the model). Its later answers carry the old run's number and are dropped; the model, once loaded,
        // stays loaded for the next run, and a call into the model returns at once through the cancel flag.
        m_fileLoading = false;
        m_waiting = 0;
        m_run = 0;
        finish();
    }

    void stop() override
    {
        if (!m_recording)
            return;
        if (m_recordOnly) {
            // record only: the file is complete; nothing else to wait for
            endRecordOnly();
            return;
        }
        stopAudio();
        m_feedTimer.stop();
        m_recording = false;
        setKeep(false);
        if (m_seg) {
            m_seg->flush();
            sendPieces();
        }
        if (m_waiting == 0)
            finish();
        else
            report(QStringLiteral("transcribing %1").arg(m_waiting));
    }

    bool isRecording() const override { return m_recording; }
    bool isBusy() const override { return m_busy; }
    int waiting() const override { return m_waiting; }

    void unloadModel() override
    {
        if (m_busy)
            return;
        if (m_holder.mutex.tryLock()) {
            m_holder.drop(true);
            m_holder.mutex.unlock();
        }
    }
    // the program's rule asks (ToolModels::unloadModel; since 0.100.0 in the program's work thread, STF4b): never waits for the
    // worker; the model's memory is freed in the calling thread
    bool unloadModelOfId(const QString &registryId) override
    {
        if (!m_holder.mutex.tryLock())
            return false;
        bool ok = true;
        if (m_holder.loaded() && m_holder.loadedId() == registryId) {
            if (m_busy)
                ok = false;
            else
                m_holder.drop(false);
        }
        m_holder.mutex.unlock();
        return ok;
    }

    QString version() const override { return m_holder.engineVersion(); }

private:
    // Qt's microphone permission and the microphone of that id (the system's own when none is chosen)
    bool pickMicrophone(const QByteArray &id, QAudioDevice *out, QString *error)
    {
        // Qt's microphone permission: Linux and Windows answer "granted"; Android asks the writer the first time (the
        // answer comes later, so this recording does not start: press Record again)
        const QMicrophonePermission permission;
        switch (QCoreApplication::instance()->checkPermission(permission)) {
        case Qt::PermissionStatus::Granted:
            break;
        case Qt::PermissionStatus::Undetermined:
            QCoreApplication::instance()->requestPermission(permission, this, [](const QPermission &) {});
            if (error)
                *error = tr("Quillbinder asks for permission to use the microphone. Allow it, then press Record again.");
            return false;
        case Qt::PermissionStatus::Denied:
            if (error)
                *error = tr("The microphone is not allowed for Quillbinder. Allow it in the system's settings.");
            return false;
        }
        QAudioDevice dev = QMediaDevices::defaultAudioInput();
        for (const QAudioDevice &d : QMediaDevices::audioInputs())
            if (!id.isEmpty() && d.id() == id)
                dev = d;
        if (dev.isNull()) {
            if (error)
                *error = tr("No microphone was found.");
            return false;
        }
        *out = dev;
        return true;
    }

    bool startAudio(const QByteArray &id, QString *error)
    {
        QAudioDevice dev;
        if (!pickMicrophone(id, &dev, error))
            return false;
        QAudioFormat f;
        f.setSampleRate(16000);
        f.setChannelCount(1);
        f.setSampleFormat(QAudioFormat::Float);
        if (!dev.isFormatSupported(f))
            f = dev.preferredFormat();
        m_format = f;
        m_source = new QAudioSource(dev, f, this);
        m_source->setBufferSize(f.bytesForDuration(200000));
        m_io = m_source->start();
        if (!m_io || m_source->error() != QAudio::NoError) {
            if (error)
                *error = tr("The microphone \"%1\" could not be opened.").arg(dev.description());
            stopAudio();
            return false;
        }
        connect(m_io, &QIODevice::readyRead, this, &Engine::readAudio);
        m_lastSound.start();
        m_micTimer.start();
        connect(m_source, &QAudioSource::stateChanged, this, [this](QAudio::State st) {
            if (st == QAudio::StoppedState && m_source && m_source->error() != QAudio::NoError && m_recording)
                microphoneLost();
        });
        return true;
    }

    // TRANSCRIPTION-11: the microphone is gone: what was recorded is kept, the recording ends, the writer is told
    void checkMicrophone()
    {
        if (m_source && m_recording && m_lastSound.isValid() && m_lastSound.elapsed() > 8000)
            microphoneLost();
    }

    void microphoneLost()
    {
        if (!m_recording || !m_source)
            return;
        const QString at = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
        const QString note = tr("The microphone stopped delivering sound at %1; what was recorded up to there is kept.").arg(at);
        // (record only has its own: Recorder::microphoneLost) the pieces already heard are written
        stop();
        if (onError)
            onError(note);
    }

    // record only: the recorder closes the file, the recording ends (report "finished" after the file is complete)
    void endRecordOnly()
    {
        if (m_recordOnly)
            QMetaObject::invokeMethod(m_recorder, [r = m_recorder] { r->end(); }, Qt::BlockingQueuedConnection);
        closeRecordOnly();
    }
    void closeRecordOnly()
    {
        m_recordOnly = false;
        m_recording = false;
        setKeep(false);
        m_busy = false;
        report(QStringLiteral("finished"));
    }

    void stopAudio()
    {
        m_micTimer.stop();
        if (m_source) {
            m_source->stop();
            m_source->deleteLater();
        }
        m_source = nullptr;
        m_io = nullptr;
    }

    void readAudio()
    {
        if (!m_io)
            return;
        const QByteArray d = m_io->readAll();
        m_lastSound.restart();
        const int bpf = m_format.bytesPerFrame();
        if (bpf <= 0)
            return;
        const int frames = int(d.size()) / bpf;
        const int ch = m_format.channelCount();
        QVector<float> inter(frames * ch);
        const char *p = d.constData();
        for (int i = 0; i < frames * ch; ++i)
            inter[i] = m_format.normalizedSampleValue(p + i * m_format.bytesPerSample());
        const QVector<float> mono = speech::toMono16k(inter.constData(), frames, ch, m_format.sampleRate());
        feed(mono);
    }

    void feedFromFile()
    {
        const int step = 1600; // 100 ms
        if (m_filePos >= m_fileAudio.size()) {
            m_feedTimer.stop();
            stop();
            return;
        }
        // a recording read as fast as possible: at most two pieces wait for the model, so the
        // memory stays small however long the recording is
        if (m_fileFast && m_waiting >= 2) {
            m_feedTimer.stop(); // pieceDone starts it again: no busy waiting
            return;
        }
        for (int round = 0; round < (m_fileFast ? 50 : 1) && m_filePos < m_fileAudio.size(); ++round) {
            const int n = int(qMin<qsizetype>(step, m_fileAudio.size() - m_filePos));
            feed(QVector<float>(m_fileAudio.constData() + m_filePos, m_fileAudio.constData() + m_filePos + n));
            m_filePos += n;
            if (m_fileFast && m_waiting >= 2)
                break;
        }
        if (m_fileFast && m_modelReady) {
            const int pct = int(100 * m_filePos / qMax<qsizetype>(1, m_fileAudio.size()));
            if (pct != m_lastPct) {
                m_lastPct = pct;
                report(QStringLiteral("reading %1").arg(pct));
            }
        }
    }

    // Record only (0.64): the microphone (or, for the tests, a WAV file in real time) into a WAV file
    bool startRecordOnly(const EngineSettings &s, QString *error, const QString &wavFile)
    {
        m_s = s;
        QVector<float> fileAudio;
        QAudioDevice device;
        if (!wavFile.isEmpty()) {
            QString e;
            if (!readWav(wavFile, &fileAudio, &e) || fileAudio.isEmpty()) {
                if (error)
                    *error = e.isEmpty() ? tr("The recording could not be read.") : e;
                return false;
            }
        } else if (!pickMicrophone(s.audioInput, &device, error)) {
            return false;
        }
        const int feedMs = QB_TEST_ENV_SET("QB_SPEECH_FAST") ? 5 : 100;
        bool ok = false;
        QString e;
        QMetaObject::invokeMethod(m_recorder, [&] { ok = m_recorder->begin(s.recordFile, device, fileAudio, feedMs, &e); },
                                  Qt::BlockingQueuedConnection);
        if (!ok) {
            if (error)
                *error = e;
            return false;
        }
        m_recordOnly = true;
        m_recording = true;
        setKeep(true);
        m_busy = true;
        report(QStringLiteral("recording"));
        return true;
    }

    void feed(const QVector<float> &mono)
    {
        if (!m_seg)
            return;
        m_seg->feed(mono.constData(), int(mono.size()));
        if (onLevel && m_levelClock.isValid() && m_levelClock.elapsed() >= 50) {
            m_levelClock.restart();
            onLevel(m_seg->level());
        }
        sendPieces();
    }

    void sendPieces()
    {
        for (const speech::Piece &piece : m_seg->take()) {
            ++m_waiting;
            QMetaObject::invokeMethod(m_worker, "process", Qt::QueuedConnection, Q_ARG(QVector<float>, piece.audio),
                                      Q_ARG(bool, piece.newParagraph), Q_ARG(int, m_run));
        }
        if (m_waiting > 0 && m_modelReady)
            report(m_recording ? activeState() : QStringLiteral("transcribing %1").arg(m_waiting));
    }

    void pieceDone(const QString &text, bool newParagraph)
    {
        m_waiting = qMax(0, m_waiting - 1);
        if (m_fileFast && m_recording && !m_feedTimer.isActive() && m_waiting < 2)
            m_feedTimer.start();
        if (!text.isEmpty() && onText)
            onText(text, newParagraph);
        if (!m_recording && m_waiting == 0)
            finish();
        else if (!m_recording)
            report(QStringLiteral("transcribing %1").arg(m_waiting));
    }

    // the run cannot go on (the file cannot be read, the model did not come): it ends, the writer has been told
    void abortRun()
    {
        watchStop("ended early");
        stopAudio();
        m_feedTimer.stop();
        m_recording = false;
        setKeep(false);
        m_fileFast = false;
        m_fileLoading = false;
        m_waiting = 0;
        m_busy = false;
        report(QStringLiteral("finished"));
    }

    void finish()
    {
        watchStop(m_run == 0 ? "cancelled" : "finished");
        m_fileFast = false;
        m_lastPct = -1;
        m_busy = false;
        report(QStringLiteral("finished"));
    }

    QString activeState() const
    {
        return m_fileFast ? QStringLiteral("reading %1").arg(qMax(0, m_lastPct)) : QStringLiteral("listening");
    }

    void report(const QString &s)
    {
        if (onState)
            onState(s);
    }

    // QB_TIMING only (STF4)
    void watchStart()
    {
        if (!qb::timing::enabled())
            return;
        m_runClock.start();
        m_watchClock.start();
        m_watch.start();
    }
    void watchStop(const char *how)
    {
        if (!m_runClock.isValid())
            return;
        m_watch.stop();
        qb::timing::print(QStringLiteral("speech run %1 ms: %2").arg(m_runClock.elapsed()).arg(QLatin1String(how)));
        m_runClock.invalidate();
    }

    // Android 0.100.0 (audit ANDROIDPKG-1): "recording" uses the microphone, "transcribing" a file does not; Android's
    // foreground service asks for the microphone's service type only for the first
    void setKeep(bool on, bool file = false)
    {
        if (m_keeping == on || !m_host)
            return;
        m_keeping = on;
        if (on)
            m_keepReason = file ? QStringLiteral("transcribing") : QStringLiteral("recording");
        m_host->keepRunning(m_keepReason, on);   // tool interface 1.3: the computer is kept awake
    }

    Holder m_holder;
    qb::tools::ToolHost *m_host = nullptr;
    bool m_keeping = false;
    QString m_keepReason = QStringLiteral("recording");
    QThread m_thread;
    Worker *m_worker = nullptr;
    EngineSettings m_s;
    QScopedPointer<speech::Segmenter> m_seg;
    QAudioSource *m_source = nullptr;
    QIODevice *m_io = nullptr;
    QAudioFormat m_format;
    QVector<float> m_fileAudio;
    qsizetype m_filePos = 0;
    QTimer m_feedTimer;
    bool m_fileFast = false;
    int m_lastPct = -1;
    QThread m_recThread;           // record only (0.64; F1: in its own thread, Recorder)
    Recorder *m_recorder = nullptr;
    bool m_recordOnly = false;
    QElapsedTimer m_levelClock;
    QElapsedTimer m_lastSound;   // when the microphone last delivered sound
    QTimer m_micTimer;
    int m_waiting = 0;
    bool m_recording = false;
    std::atomic<bool> m_busy{false};   // (read by the program's unload request in its work thread: STF4b)
    bool m_modelReady = false;
    bool m_fileLoading = false;   // the worker is reading the recording (TRANSCRIPTION-6)
    int m_run = 0;                // the number of the run in progress (Holder::runId); 0 after Cancel
    // QB_TIMING only (STF4): the window thread's watch during a run
    static constexpr int kWatchMs = 25;
    static constexpr int kLateMs = 100;
    QTimer m_watch;
    QElapsedTimer m_watchClock, m_runClock;
};

} // namespace

extern "C" Q_DECL_EXPORT speech::EngineInterface *qb_speech_impl_create()
{
    audiobackend::avoidUnconfiguredPipeWire(); // 0.80.0: before Qt Multimedia looks for a microphone
    return new Engine;
}

#include "SpeechEngine.moc"
