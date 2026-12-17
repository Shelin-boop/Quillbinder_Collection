#include "ui/handwriting/OnnxRecognizer.h"

#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/Power.h"
#include "ui/AiEngineBar.h"
#include "ui/AiModelForm.h"
#include "ui/handwriting/HandLearning.h"
#include "ui/handwriting/HandwritingSettings.h"
#include "ui/handwriting/LearningStore.h"

#include "third_party/onnxruntime/onnxruntime_c_api.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QPainter>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QThread>
#include <QVBoxLayout>
#include <cstdio>
#include <memory>

namespace qb {
namespace handwriting {

namespace {

constexpr int kModelHeight = 96;
constexpr int kPadding = 16;
constexpr int kWidthMultiple = 8;
constexpr int kStepWidth = 8;
constexpr qint64 kModelBytes = qint64(150) * 1024 * 1024;
constexpr qint64 kListBytes = qint64(40) * 1024 * 1024;
const char *const kModelId = "handwriting-ppocrv6-small";

QString tr(const char *s) { return QCoreApplication::translate("qb::handwriting::OnnxRecognizer", s); }

// The C library, opened once and kept for the life of the program (an ONNX Runtime is not unloaded: its threads may still wind down).
struct Runtime {
    QLibrary lib;
    const OrtApi *api = nullptr;
    QString path;
};

Runtime *openRuntime(const QString &path, QString *error)
{
    static QHash<QString, Runtime *> opened;
    if (Runtime *r = opened.value(path))
        return r;
    auto *r = new Runtime;
    r->path = path;
    r->lib.setFileName(path);
    if (!r->lib.load()) {
        if (error)
            *error = tr("The handwriting engine could not be loaded: %1").arg(r->lib.errorString());
        delete r;
        return nullptr;
    }
    using GetBase = const OrtApiBase *(ORT_API_CALL *)();
    auto getBase = reinterpret_cast<GetBase>(r->lib.resolve("OrtGetApiBase"));
    const OrtApiBase *base = getBase ? getBase() : nullptr;
    // the header's version, or an older one the library may know (the structure only grows)
    for (int v = ORT_API_VERSION; base && !r->api && v >= 16; --v)
        r->api = base->GetApi(uint32_t(v));
    if (!r->api) {
        if (error)
            *error = tr("The handwriting engine does not offer the interface this version needs.");
        delete r;
        return nullptr;
    }
    opened.insert(path, r);
    return r;
}

} // namespace

struct OnnxRecognizer::Session {
    Runtime *rt = nullptr;
    OrtEnv *env = nullptr;
    OrtSession *session = nullptr;
    OrtMemoryInfo *memory = nullptr;
    QByteArray inputName, outputName;
    QByteArray featureName; // 0.105.0 (item 251): the last layer's input, a second output of the copy the program runs
    QString lastError;

    bool check(OrtStatus *st)
    {
        if (!st)
            return true;
        lastError = QString::fromUtf8(rt->api->GetErrorMessage(st));
        rt->api->ReleaseStatus(st);
        return false;
    }
    ~Session()
    {
        if (!rt)
            return;
        if (session)
            rt->api->ReleaseSession(session);
        if (memory)
            rt->api->ReleaseMemoryInfo(memory);
        if (env)
            rt->api->ReleaseEnv(env);
    }
    // `bytes` not empty: the model from memory (the copy with the features as a second output), else the file
    bool open(const QString &model, const QByteArray &bytes, int threads)
    {
        const OrtApi *a = rt->api;
        if (!check(a->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "quillbinder", &env)))
            return false;
        OrtSessionOptions *opts = nullptr;
        if (!check(a->CreateSessionOptions(&opts)))
            return false;
        // CPU provider only (the default); the arena and the memory pattern are off: the width of every line differs
        check(a->SetIntraOpNumThreads(opts, qMax(1, threads)));
        check(a->SetInterOpNumThreads(opts, 1));
        check(a->SetSessionGraphOptimizationLevel(opts, ORT_ENABLE_ALL));
        check(a->DisableCpuMemArena(opts));
        check(a->DisableMemPattern(opts));
#ifdef _WIN32
        const std::wstring path = model.toStdWString();
        const bool ok = !bytes.isEmpty() ? check(a->CreateSessionFromArray(env, bytes.constData(), size_t(bytes.size()), opts, &session))
                                         : check(a->CreateSession(env, path.c_str(), opts, &session));
#else
        const QByteArray path = QFile::encodeName(model);
        const bool ok = !bytes.isEmpty() ? check(a->CreateSessionFromArray(env, bytes.constData(), size_t(bytes.size()), opts, &session))
                                         : check(a->CreateSession(env, path.constData(), opts, &session));
#endif
        a->ReleaseSessionOptions(opts);
        if (!ok)
            return false;
        if (!check(a->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memory)))
            return false;
        OrtAllocator *alloc = nullptr;
        if (!check(a->GetAllocatorWithDefaultOptions(&alloc)))
            return false;
        char *name = nullptr;
        if (!check(a->SessionGetInputName(session, 0, alloc, &name)))
            return false;
        inputName = name;
        alloc->Free(alloc, name);
        name = nullptr;
        if (!check(a->SessionGetOutputName(session, 0, alloc, &name)))
            return false;
        outputName = name;
        alloc->Free(alloc, name);
        size_t outputs = 0;
        if (check(a->SessionGetOutputCount(session, &outputs)) && outputs >= 2) {
            name = nullptr;
            if (check(a->SessionGetOutputName(session, 1, alloc, &name))) {
                featureName = name;
                alloc->Free(alloc, name);
            }
        }
        return true;
    }
    // frames of one input; false with lastError. 0.105.0 (item 251): with `layer`, its rows of the logits are computed from the features;
    // with `capture`, the features and the model's own logits are kept (the training's lines)
    bool run(const OnnxRecognizer::Input &in, int classes, Frames *out, const PersonalLayer *layer = nullptr, TrainingLine *capture = nullptr)
    {
        const OrtApi *a = rt->api;
        const int64_t shape[4] = {1, 3, in.height, in.width};
        OrtValue *input = nullptr;
        if (!check(a->CreateTensorWithDataAsOrtValue(memory, const_cast<float *>(in.data.constData()), size_t(in.data.size()) * sizeof(float),
                                                     shape, 4, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &input)))
            return false;
        const bool features = !featureName.isEmpty() && ((layer && layer->valid()) || capture);
        const char *inNames[1] = {inputName.constData()};
        const char *outNames[2] = {outputName.constData(), featureName.constData()};
        OrtValue *output[2] = {nullptr, nullptr};
        const bool ran = check(a->Run(session, nullptr, inNames, &input, 1, outNames, features ? 2 : 1, output));
        a->ReleaseValue(input);
        if (!ran)
            return false;
        bool ok = false;
        auto dimsOf = [&](OrtValue *v) {
            QVector<int64_t> dims;
            OrtTensorTypeAndShapeInfo *info = nullptr;
            if (v && check(a->GetTensorTypeAndShape(v, &info))) {
                size_t n = 0;
                if (check(a->GetDimensionsCount(info, &n))) {
                    dims.resize(static_cast<qsizetype>(n));
                    if (!check(a->GetDimensions(info, dims.data(), n)))
                        dims.clear();
                }
                a->ReleaseTensorTypeAndShapeInfo(info);
            }
            return dims;
        };
        const QVector<int64_t> dims = dimsOf(output[0]);
        float *data = nullptr;
        if (dims.size() == 4 && dims[0] == 1 && dims[1] == classes && dims[2] == 1 && dims[3] > 0 && check(a->GetTensorMutableData(output[0], reinterpret_cast<void **>(&data)))) {
            const int steps = int(dims[3]);
            // the features: (1, steps, dim)
            const float *feat = nullptr;
            int dim = 0;
            if (features) {
                const QVector<int64_t> fd = dimsOf(output[1]);
                float *fdata = nullptr;
                if (fd.size() == 3 && fd[0] == 1 && fd[1] == steps && fd[2] > 0 && check(a->GetTensorMutableData(output[1], reinterpret_cast<void **>(&fdata)))) {
                    feat = fdata;
                    dim = int(fd[2]);
                }
            }
            if (capture && feat) {
                capture->steps = steps;
                capture->features = QVector<float>(feat, feat + qsizetype(steps) * dim);
                capture->logits = QVector<float>(data, data + qsizetype(steps) * classes);
            }
            if (layer && layer->valid() && feat && dim == layer->dim && classes == layer->classes) {
                QVector<float> mine(data, data + qsizetype(steps) * classes);
                layer->apply(feat, steps, mine.data());
                *out = Frames::fromLogits(mine.constData(), classes, steps);
            } else {
                *out = Frames::fromLogits(data, classes, steps);
            }
            ok = true;
        } else if (lastError.isEmpty()) {
            lastError = tr("The model's output has an unexpected shape.");
        }
        for (OrtValue *v : output)
            if (v)
                a->ReleaseValue(v);
        return ok;
    }
};

OnnxRecognizer::Sources OnnxRecognizer::installedSources(const QStringList &languages)
{
    Sources s;
    s.runtimeLibrary = ai::onnxRuntimeLibrary();
    const ai::Catalog &cat = ai::Catalog::builtIn();
    if (const ai::CatalogModel *m = cat.model(QString::fromLatin1(kModelId))) {
        s.model = ai::modelFile(*m, QStringLiteral("model"));
        s.codec = ai::modelFile(*m, QStringLiteral("extra"));
        s.memoryBytes = qint64(m->memoryMB) * 1024 * 1024;
    }
    for (const QString &l : languages) {
        if (const ai::CatalogModel *w = cat.model(QStringLiteral("wordlist-") + l)) {
            const QString f = ai::modelFile(*w, QStringLiteral("model"));
            if (!f.isEmpty()) {
                s.wordLists.insert(l, f);
                s.memoryBytes += qint64(w->memoryMB) * 1024 * 1024;
            }
        }
    }
    return s;
}

OnnxRecognizer::OnnxRecognizer(QObject *parent, modelmem::ModelMemory *memory, SourceProvider provider)
    : Recognizer(parent), m_memory(memory ? memory : &modelmem::ModelMemory::instance()),
      m_provider(provider ? provider : SourceProvider(&OnnxRecognizer::installedSources))
{
    m_pool.setMaxThreadCount(1);
    m_trainPool.setMaxThreadCount(1);
    m_guard->object = this;
}

OnnxRecognizer::~OnnxRecognizer()
{
    {
        // (STF4c) an unload of the registry's work thread that runs now ends first; a later one does not reach this object
        QMutexLocker g(&m_guard->lock);
        m_guard->object = nullptr;
    }
    m_closing = true;
    m_pool.clear();
    m_pool.waitForDone();
    m_trainPool.waitForDone(); // (the training ends at its next step: it asks m_closing)
    const bool was = m_loaded.load();
    {
        QMutexLocker lock(&m_mutex);
        unloadLocked();
    }
    if (was)
        m_memory->modelUnloaded(memoryId());
}

bool OnnxRecognizer::isInstalled() const
{
    const Sources s = m_provider(QStringList());
    return !s.runtimeLibrary.isEmpty() && QFileInfo::exists(s.runtimeLibrary) && !s.model.isEmpty() && QFileInfo::exists(s.model)
        && !s.codec.isEmpty() && QFileInfo::exists(s.codec);
}

QStringList OnnxRecognizer::languages() const
{
    return isInstalled() ? modelLanguages() : QStringList();
}

OnnxRecognizer::Input OnnxRecognizer::prepareInput(const QImage &picture)
{
    Input in;
    in.height = kModelHeight;
    // on white (a see-through picture counts as white where it is empty), one gray channel
    QImage flat(picture.size(), QImage::Format_RGB32);
    flat.fill(Qt::white);
    {
        QPainter p(&flat);
        p.drawImage(0, 0, picture);
    }
    const QImage gray = flat.convertToFormat(QImage::Format_Grayscale8);
    in.pictureWidth = gray.width();
    const int ph = qMax(1, gray.height());
    in.scale = double(kModelHeight) / ph;
    const int w = qMax(1, int(std::lround(gray.width() * in.scale)));
    const QImage scaled = gray.scaled(w, kModelHeight, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const int total = kPadding + w + kPadding;
    in.width = (total + kWidthMultiple - 1) / kWidthMultiple * kWidthMultiple;
    const qint64 plane = qint64(in.width) * kModelHeight;
    in.data.fill(0.0f, int(3 * plane));   // white is 0
    for (int y = 0; y < kModelHeight; ++y) {
        const uchar *row = scaled.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const float v = 1.0f - row[x] / 255.0f;
            const qint64 at = qint64(y) * in.width + kPadding + x;
            in.data[int(at)] = v;
            in.data[int(plane + at)] = v;
            in.data[int(2 * plane + at)] = v;
        }
    }
    return in;
}

bool OnnxRecognizer::ensureLoaded(const QStringList &languages, QString *error)
{
    const Sources s = m_provider(languages);
    if (s.runtimeLibrary.isEmpty() || s.model.isEmpty() || s.codec.isEmpty()) {
        if (error)
            *error = tr("Handwriting is not installed.");
        return false;
    }
    if (!m_session) {
        Runtime *rt = openRuntime(s.runtimeLibrary, error);
        if (!rt)
            return false;
        QFile cf(s.codec);
        if (!cf.open(QIODevice::ReadOnly)) {
            if (error)
                *error = tr("The handwriting model's files could not be read.");
            return false;
        }
        QString why;
        m_codec = Codec::fromJson(cf.readAll(), &why);
        if (!m_codec.valid()) {
            if (error)
                *error = tr("The handwriting model's codec could not be read: %1").arg(why);
            return false;
        }
        // 0.105.0 (item 251): the copy the program runs gets the last layer's input as a second output (the training and the writer's
        // own rows need it); a model that is not as expected runs as it is
        QByteArray withFeatures;
        {
            QFile mf(s.model);
            const QByteArray bytes = mf.open(QIODevice::ReadOnly) ? mf.readAll() : QByteArray();
            m_modelSha = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
            QString headWhy;
            if (bytes.isEmpty() || !readHead(bytes, m_codec.classes, &m_head, &withFeatures, &headWhy)) {
                m_head = Head();
                withFeatures.clear();
                if (!bytes.isEmpty())
                    std::fprintf(stderr, "Handwriting: the model's last layer is not known (%s): it is not trained here\n", qPrintable(headWhy));
            }
        }
        auto session = std::make_unique<Session>();
        session->rt = rt;
        bool opened = session->open(s.model, withFeatures, m_memory->aiThreads());
        if (!opened && !withFeatures.isEmpty()) {
            // (the copy was refused: the file as it is)
            std::fprintf(stderr, "Handwriting: the model with the features could not be opened (%s): opened as it is\n", qPrintable(session->lastError));
            m_head = Head();
            session = std::make_unique<Session>();
            session->rt = rt;
            opened = session->open(s.model, QByteArray(), m_memory->aiThreads());
        }
        if (!opened) {
            if (error)
                *error = tr("The handwriting model could not be loaded: %1").arg(session->lastError);
            return false;
        }
        m_session = std::move(session);
        m_loaded = true;
        // the writer's own rows, when they were trained for this model
        m_personal = PersonalLayer();
        QFile lf(PersonalLayer::file());
        PersonalLayer layer;
        if (m_head.valid() && lf.open(QIODevice::ReadOnly) && PersonalLayer::fromBytes(lf.readAll(), &layer) && layer.modelSha == m_modelSha
            && layer.dim == m_head.dim && layer.classes == m_codec.classes)
            m_personal = layer;
    }
    for (const QString &l : languages) {
        const QString f = s.wordLists.value(l);
        if (f.isEmpty() || m_lists.contains(l))
            continue;
        auto list = std::make_shared<WordList>();
        if (list->loadGzip(f))
            m_lists.insert(l, list);
    }
    return true;
}

void OnnxRecognizer::unloadLocked()
{
    m_session.reset();
    m_head = Head();
    m_personal = PersonalLayer();
    m_lists.clear();
    m_codec = Codec();
    m_loaded = false;
}

bool OnnxRecognizer::unloadIfIdle()
{
    if (!m_mutex.tryLock())
        return false;
    unloadLocked();
    m_mutex.unlock();
    return true;
}

Result OnnxRecognizer::readNow(const Request &request)
{
    QMutexLocker lock(&m_mutex);
    return readLocked(request);
}

Result OnnxRecognizer::readLocked(const Request &request)
{
    Result r;
    if (request.picture.isNull()) {
        r.ok = true;
        return r;
    }
    QStringList langs;
    for (const QString &l : request.languages)
        if (hasModelFor(l) && !langs.contains(l))
            langs << l;
    QString error;
    if (!ensureLoaded(langs, &error)) {
        r.error = error;
        return r;
    }
    const Input in = prepareInput(request.picture);
    Frames frames;
    if (!m_session->run(in, m_codec.classes, &frames, m_personal.valid() ? &m_personal : nullptr)) {
        r.error = tr("The line could not be read: %1").arg(m_session->lastError);
        return r;
    }
    // the characters as read, or the best of the languages' word layers
    QList<const WordList *> lists;
    if (m_wordLayer)
        for (const QString &l : langs)
            lists << m_lists.value(l).get();   // none for a language without an installed list: it is skipped
    const LayerResult best = readBest(frames, m_codec, lists);
    r.ok = true;
    const double pictureW = request.picture.width(), pictureH = request.picture.height();
    for (const LayerWord &lw : best.words) {
        Word w;
        w.text = lw.text;
        w.alternatives = lw.alternatives;
        w.confidence = lw.confidence;
        // the steps are 8 px of the model's input; its picture starts 16 px in
        const double x0 = ((lw.frameFrom * kStepWidth - kPadding) / in.scale);
        const double x1 = (((lw.frameTo + 1) * kStepWidth - kPadding) / in.scale);
        const double left = qBound(0.0, x0, pictureW), right = qBound(left, x1, pictureW);
        w.box = QRectF(left, 0, qMax(1.0, right - left), pictureH);
        r.words << w;
    }
    return r;
}

void OnnxRecognizer::recognize(const Request &request, const std::function<void(const Result &)> &done)
{
    auto fail = [this, done](const QString &why) {
        Result r;
        r.error = why;
        QMetaObject::invokeMethod(this, [done, r] { done(r); }, Qt::QueuedConnection);
    };
    if (!isInstalled()) {
        fail(tr("Handwriting is not installed."));
        return;
    }
    QStringList langs;
    for (const QString &l : request.languages)
        if (hasModelFor(l) && !langs.contains(l))
            langs << l;
    // the registry first, on this (the main) thread: the memory rule may refuse, and other models may be unloaded for it
    const Sources s = m_provider(langs);
    qint64 bytes = s.memoryBytes > 0 ? s.memoryBytes : kModelBytes + kListBytes * s.wordLists.size();
    QPointer<OnnxRecognizer> self(this);
    auto unloader = [guard = m_guard](const QString &) {   // (STF4c) may run in the registry's work thread
        QMutexLocker g(&guard->lock);
        return guard->object ? guard->object->unloadIfIdle() : true;
    };
    // 0.100.0 (STF4b): the models that must go are unloaded in the registry's work thread, not here; the request is made again
    // when an unload is done (nothing waits in this thread)
    const modelmem::Decision d = m_memory->requestLoad(memoryId(), tr("Handwriting"), bytes, QStringLiteral("ram"), unloader,
                                                       modelmem::ModelMemory::Unload::InBackground);
    if (!d.waitFor.isEmpty()) {
        auto once = std::make_shared<QMetaObject::Connection>();
        *once = connect(m_memory, &modelmem::ModelMemory::unloadFinished, this, [this, once, request, done] {
            QObject::disconnect(*once);
            if (!m_closing)
                recognize(request, done);
        });
        return;
    }
    if (!d.allowed) {
        fail(d.reason.isEmpty() ? tr("There is not enough memory to load the handwriting model.") : d.reason);
        return;
    }
    m_pool.start([self, request, done, unloader]() {
        if (!self || self->m_closing)
            return;
        modelmem::ModelMemory::lowerThreadPriority();
        const bool wasLoaded = self->m_loaded.load();
        Result r = self->readNow(request);
        modelmem::ModelMemory *mm = self->m_memory;
        const QString id = self->memoryId();
        const bool nowLoaded = self->m_loaded.load();
        if (self->m_closing)
            return;
        QMetaObject::invokeMethod(self.data(), [self, mm, id, wasLoaded, nowLoaded, unloader, done, r] {
            if (nowLoaded && !wasLoaded)
                mm->modelLoaded(id, unloader);
            else if (nowLoaded)
                mm->modelUsed(id);
            else
                mm->cancelLoad(id);
            done(r);
        }, Qt::QueuedConnection);
    });
}

// ---------------------------------------------------------------- 0.105.0 (item 251): the writer's own last layer

bool OnnxRecognizer::learnLater()
{
    if (m_training.load() || m_closing.load() || !HandwritingConfig::instance().get().learning || !isInstalled())
        return false;
    const int lines = LearningStore::count();
    const int tried = QSettings().value(QStringLiteral("handwriting/layerTriedAt"), 0).toInt();
    if (lines < kTrainFrom || (tried > 0 && lines - tried < kTrainAgainAfter && tried <= lines))
        return false;
    // never on battery, never in the energy-saving mode (item 233)
    if (power::readSource() == power::Source::Battery || power::savingActive())
        return false;
    m_training = true;
    QPointer<OnnxRecognizer> self(this);
    m_trainPool.start([self]() {
        if (!self || self->m_closing)
            return;
        modelmem::ModelMemory::lowerThreadPriority();
        self->trainNow();
        self->m_training = false;
    });
    return true;
}

void OnnxRecognizer::forgetPersonal()
{
    QMutexLocker lock(&m_mutex);
    m_personal = PersonalLayer();
}

TrainReport OnnxRecognizer::trainNow()
{
    TrainReport rep;
    const QList<LearningStore::Line> all = LearningStore::all();
    QList<TrainingLine> lines;
    Head head;
    int blank = 0;
    for (const LearningStore::Line &line : all) {
        if (m_closing.load()) {
            rep.why = QStringLiteral("closing");
            return rep;
        }
        const QImage picture(line.picture);
        if (picture.isNull())
            continue;
        QMutexLocker lock(&m_mutex);
        // (the model the writer just used; one that was unloaded meanwhile is not loaded for this, outside the memory registry:
        // the training is tried again after the next correction)
        if (!m_loaded.load() || !m_session || !m_head.valid()) {
            rep.why = !m_head.valid() && m_loaded.load() ? QStringLiteral("the model's last layer is not known") : QStringLiteral("the model is not loaded");
            return rep;
        }
        head = m_head;
        blank = m_codec.blank;
        TrainingLine tl;
        tl.labels = labelsOf(line.text, m_codec);
        Frames frames;
        if (tl.labels.isEmpty() || !m_session->run(prepareInput(picture), m_codec.classes, &frames, nullptr, &tl) || tl.steps <= 0)
            continue;
        lines << tl;
    }
    QSettings().setValue(QStringLiteral("handwriting/layerTriedAt"), int(all.size()));
    PersonalLayer layer;
    QElapsedTimer sincePower;
    sincePower.start();
    bool unplugged = false;
    rep = train(head, lines, blank, &layer, [this, &sincePower, &unplugged] {
        // (the power source is read every two seconds, not at every line)
        if (!unplugged && sincePower.elapsed() >= 2000) {
            sincePower.restart();
            unplugged = power::readSource() == power::Source::Battery || power::savingActive();
        }
        return m_closing.load() || unplugged;
    });
    std::fprintf(stderr, "Handwriting: the last layer trained on %d line(s), %d held back: errors per character %.3f -> %.3f (%s)%s%s\n",
                 rep.trainLines, rep.heldLines, rep.errorsBefore, rep.errorsAfter, rep.used ? "used" : "not used",
                 rep.why.isEmpty() ? "" : ": ", qPrintable(rep.why));
    if (!rep.used)
        return rep;
    layer.lines = int(all.size());
    layer.trainedAt = QDateTime::currentMSecsSinceEpoch();
    QMutexLocker lock(&m_mutex);
    layer.modelSha = m_modelSha;
    QSaveFile f(PersonalLayer::file());
    if (f.open(QIODevice::WriteOnly) && f.write(layer.toBytes()) >= 0 && f.commit())
        m_personal = layer;
    return rep;
}

OnnxRecognizer *installOnnxRecognizer(QObject *parent)
{
    OnnxRecognizer *r = nullptr;
    if (!Recognizer::current()) {
        r = new OnnxRecognizer(parent);
        Recognizer::setCurrent(r);
    }
    Recognizer::Installer inst;
    inst.install = [](QWidget *parentWidget) {
        QDialog dlg(parentWidget);
        dlg.setObjectName(QStringLiteral("hwInstallDialog"));
        dlg.setWindowTitle(QCoreApplication::translate("qb::handwriting::OnnxRecognizer", "Install Handwriting"));
        auto *lay = new QVBoxLayout(&dlg);
        // 0.100.0 (item 135): the engine line and the model menus (engine, language) instead of a list; a model that is not
        // downloaded opens the download window
        auto *bar = new AiEngineBar(ai::handwritingEngineId(), &dlg);
        bar->setObjectName(QStringLiteral("hwEngineBar"));
        lay->addWidget(bar);
        auto *form = new AiModelForm({QStringLiteral("handwriting"), QStringLiteral("wordlist")}, &dlg);
        form->setObjectName(QStringLiteral("hwModelForm"));
        lay->addWidget(form);
        lay->addStretch(1);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        lay->addWidget(buttons);
        dlg.resize(560, 320);
        dlg.exec();
    };
    inst.status = []() -> QString {
        const ai::PackageState p = ai::package(ai::handwritingEngineId());
        const ai::Catalog &cat = ai::Catalog::builtIn();
        const ai::CatalogModel *m = cat.model(QString::fromLatin1(kModelId));
        const bool model = m && ai::isInstalled(*m);
        QStringList lists;
        for (const QString &l : modelLanguages())
            if (const ai::CatalogModel *w = cat.model(QStringLiteral("wordlist-") + l))
                if (ai::isInstalled(*w))
                    lists << l;
        if (p.usable() && model)
            return QCoreApplication::translate("qb::handwriting::OnnxRecognizer", "Installed: the engine, the line model and the word lists of %1.")
                .arg(lists.isEmpty() ? QCoreApplication::translate("qb::handwriting::OnnxRecognizer", "no language") : lists.join(QStringLiteral(", ")));
        QStringList missing;
        if (!p.usable())
            missing << QCoreApplication::translate("qb::handwriting::OnnxRecognizer", "the engine");
        if (!model)
            missing << QCoreApplication::translate("qb::handwriting::OnnxRecognizer", "the line model");
        return QCoreApplication::translate("qb::handwriting::OnnxRecognizer", "Not installed yet: %1. Install it to write by hand.").arg(missing.join(QStringLiteral(", ")));
    };
    inst.remove = []() {
        const ai::Catalog &cat = ai::Catalog::builtIn();
        for (const ai::CatalogModel &m : cat.ofKinds({QStringLiteral("handwriting"), QStringLiteral("wordlist")}))
            ai::removeModel(m);
    };
    Recognizer::setInstaller(inst);
    return r;
}

} // namespace handwriting
} // namespace qb
