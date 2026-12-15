#include "core/AiEngine.h"
#include "core/Power.h"

#include "core/Addons.h"
#include "core/VoiceEngine.h"
#include "core/ModelMemory.h"
#include "core/TestSwitches.h"
#include "core/Timing.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#if defined(Q_OS_WIN)
#include "core/WinDll.h"
#endif
#include <QMutexLocker>
#include <QPointer>
#include <QSet>
#include <QThread>
#include <algorithm>
#include <cstring>

#if defined(Q_OS_LINUX)
#include <link.h>
#endif
#if defined(Q_OS_ANDROID)
#include <dlfcn.h>
#endif

namespace qb {
namespace ai {

QString aiEngineId() { return QStringLiteral("ai-engine"); }
QString handwritingEngineId() { return QStringLiteral("handwriting-engine"); }

PackageState package(const QString &id)
{
    PackageState s;
    for (const addons::Installed &a : addons::installedAddons()) {
        if (a.manifest.id != id)
            continue;
        s.installed = true;
        s.enabled = a.enabled;
        s.fitsRuntime = !a.otherRuntime;
        s.version = a.manifest.version;
        s.dir = a.dir;
        break;
    }
    return s;
}

namespace {

QString engineLibDir(const PackageState &p) { return p.dir + QStringLiteral("/engine/lib"); }

// The registry of ModelMemory belongs to its thread (the main thread): a call from a worker waits for it. 0.100.0 (STF4): with
// QB_TIMING, a line per call says how long the worker waited and how much of that the window thread spent on the call itself.
template <typename F>
auto onThreadOf(QObject *context, const char *what, F fn) -> decltype(fn())
{
    using R = decltype(fn());
    if (!context || QThread::currentThread() == context->thread())
        return fn();
    const bool timed = timing::enabled();
    QElapsedTimer waited;
    if (timed)
        waited.start();
    qint64 ran = 0;
    auto timedFn = [&fn, &ran, timed]() -> R {
        QElapsedTimer t;
        if (timed)
            t.start();
        if constexpr (std::is_void_v<R>) {
            fn();
            ran = timed ? t.elapsed() : 0;
        } else {
            R r = fn();
            ran = timed ? t.elapsed() : 0;
            return r;
        }
    };
    auto done = [&] {
        if (timed)
            timing::print(QStringLiteral("registry %1 %2 ms: window thread %3").arg(QLatin1String(what)).arg(waited.elapsed()).arg(ran));
    };
    if constexpr (std::is_void_v<R>) {
        QMetaObject::invokeMethod(context, timedFn, Qt::BlockingQueuedConnection);
        done();
    } else {
        R r{};
        QMetaObject::invokeMethod(context, [&r, &timedFn] { r = timedFn(); }, Qt::BlockingQueuedConnection);
        done();
        return r;
    }
}

#if defined(Q_OS_LINUX)
// The libraries the engine brings, by the names the system's loader knows them by. When an add-on has loaded a library of
// one of these names from a folder of its own (Speech Transcription up to 1.9 brings its own whisper.cpp), the loader would
// give libqbai that one instead of the engine's (it goes by the name), and the two ggml versions would meet: refused.
struct LoadedScan {
    QString ownDir;
    QStringList foreign;
};

int scanLoaded(struct dl_phdr_info *info, size_t, void *data)
{
    auto *scan = static_cast<LoadedScan *>(data);
    if (!info->dlpi_name || !*info->dlpi_name)
        return 0;
    const QFileInfo fi(QString::fromLocal8Bit(info->dlpi_name));
    const QString name = fi.fileName();
    static const QStringList clash = {QStringLiteral("libwhisper.so.1"), QStringLiteral("libllama.so.1"),
                                      QStringLiteral("libmtmd.so.1"), QStringLiteral("libggml.so.1"),
                                      QStringLiteral("libggml-base.so.1"), QStringLiteral("libqwentts.so.0"),
                                      QStringLiteral("libsonic.so.0")};
    if (!clash.contains(name))
        return 0;
    const QString dir = QFileInfo(fi.absolutePath()).canonicalFilePath();
    if (!scan->ownDir.isEmpty() && dir != scan->ownDir)
        scan->foreign << QDir::toNativeSeparators(fi.absoluteFilePath());
    return 0;
}

QStringList foreignEngineLibraries(const QString &libraryPath)
{
    LoadedScan scan;
    scan.ownDir = QFileInfo(QFileInfo(libraryPath).absolutePath()).canonicalFilePath();
    dl_iterate_phdr(scanLoaded, &scan);
    return scan.foreign;
}
#else
QStringList foreignEngineLibraries(const QString &) { return {}; }
#endif

#if defined(Q_OS_ANDROID)
// Android 0.100.0: Android's loader finds the libraries a library needs among those it has loaded already (by name) and
// in the app's own folders; it does not look beside the library. The engine's parts are loaded first, by their full
// paths, in the order they need each other, so that libqbai (and ggml's processor modules) find them by name. They stay
// loaded, as the engine does once it is loaded.
void preloadEngineParts(const QString &libraryPath, const QStringList &names)
{
    const QString dir = QFileInfo(libraryPath).absolutePath();
    for (const QString &n : names) {
        const QString f = dir + QLatin1Char('/') + n;
        if (QFileInfo::exists(f))
            dlopen(QFile::encodeName(f).constData(), RTLD_NOW | RTLD_GLOBAL);
    }
}
#endif

} // namespace

QString onnxRuntimeLibrary()
{
    const PackageState p = package(handwritingEngineId());
    if (!p.usable())
        return QString();
#if defined(Q_OS_WIN)
    const QString f = engineLibDir(p) + QStringLiteral("/onnxruntime.dll");
    return QFileInfo::exists(f) ? f : QString();
#elif defined(Q_OS_ANDROID)
    const QString f = engineLibDir(p) + QStringLiteral("/libonnxruntime.so");   // (Android 0.100.0: the AAR's library)
    return QFileInfo::exists(f) ? f : QString();
#else
    const QDir dir(engineLibDir(p));
    const QStringList found = dir.entryList({QStringLiteral("libonnxruntime.so.1*")}, QDir::Files, QDir::Name);
    return found.isEmpty() ? QString() : dir.filePath(found.first());
#endif
}

// ------------------------------------------------------------------ devices

QString Device::where() const
{
    return gpu ? QStringLiteral("gpu:") + name : QStringLiteral("ram");
}

Device pickDevice(const QList<Device> &devices, const QString &choice, qint64 bytes, QString *why)
{
    if (why)
        why->clear();
    Device cpu;
    cpu.name = QCoreApplication::translate("qb::ai", "Processor (CPU)");
    if (!devices.isEmpty() && !devices.first().gpu)
        cpu = devices.first();
    // 0.104.0 (item 233): the energy-saving mode uses no graphics card, whatever the choice (Read Aloud, Speech Transcription)
    if (power::savingActive()) {
        if (why && choice != QLatin1String("cpu"))
            *why = QCoreApplication::translate("qb::ai", "Energy-saving mode: the processor is used.");
        return cpu;
    }
    if (choice.startsWith(QLatin1String("gpu:"))) {
        for (const Device &d : devices)
            if (d.gpu && d.where() == choice)
                return d;
        if (why)
            *why = QCoreApplication::translate("qb::ai", "The graphics card \"%1\" was not found; the processor is used.")
                       .arg(choice.mid(4));
        return cpu;
    }
    if (choice != QLatin1String("auto"))
        return cpu;
    QList<Device> fits;
    bool anyCard = false;
    for (const Device &d : devices) {
        if (!d.gpu)
            continue;
        anyCard = true;
        if (bytes > 0 && d.free >= bytes)
            fits << d;
    }
    if (fits.isEmpty()) {
        if (why && anyCard)
            *why = QCoreApplication::translate("qb::ai", "The model does not fit into the free memory of the graphics card; "
                                                         "the processor is used.");
        return cpu;
    }
    std::stable_sort(fits.begin(), fits.end(), [](const Device &a, const Device &b) {
        if (a.integrated != b.integrated)
            return !a.integrated;   // a card with memory of its own first
        return a.free > b.free;
    });
    return fits.first();
}

namespace devicespeed {

namespace {
QString keyOf(const QString &modelId, const QString &where)
{
    QString w = where;
    w.replace(QLatin1Char('/'), QLatin1Char('_'));   // (a key's parts are separated by "/")
    return QStringLiteral("aiDeviceSpeed/%1/%2").arg(modelId, w);
}
} // namespace

void record(const QString &modelId, const QString &where, double soundSeconds, qint64 elapsedMs)
{
    if (modelId.isEmpty() || where.isEmpty() || soundSeconds < 1.0 || elapsedMs <= 0)
        return;   // (a short piece says little about the speed)
    QSettings s;
    const double now = double(elapsedMs) / 1000.0 / soundSeconds;
    const double before = s.value(keyOf(modelId, where), -1.0).toDouble();
    s.setValue(keyOf(modelId, where), before > 0 ? (before + now) / 2.0 : now);
}

double measured(const QString &modelId, const QString &where) { return QSettings().value(keyOf(modelId, where), -1.0).toDouble(); }

QString autoChoice(const QString &modelId, const QList<Device> &devices)
{
    const Device *card = nullptr;
    for (const Device &d : devices)
        if (d.gpu && (!card || (card->integrated && !d.integrated)))
            card = &d;
    if (!card)
        return QStringLiteral("cpu");
    const double cpu = measured(modelId, QStringLiteral("ram")), gpu = measured(modelId, card->where());
    if (cpu <= 0)
        return QStringLiteral("cpu");
    if (gpu <= 0)
        return card->where();
    return gpu < cpu ? card->where() : QStringLiteral("cpu");
}

void forget() { QSettings().remove(QStringLiteral("aiDeviceSpeed")); }

} // namespace devicespeed

QList<QPair<QString, QString>> deviceChoices(const QList<Device> &devices)
{
    QList<QPair<QString, QString>> out;
    out << qMakePair(QStringLiteral("auto"), QCoreApplication::translate("qb::ai", "Automatic"));
    out << qMakePair(QStringLiteral("cpu"), QCoreApplication::translate("qb::ai", "Processor (CPU)"));
    for (const Device &d : devices)
        if (d.gpu)
            out << qMakePair(d.where(), d.name);
    return out;
}

// ------------------------------------------------------------------ the engine

Engine &Engine::instance()
{
    // kept for the whole run (the engine's libraries are not unloaded at exit); its signals belong to the main thread
    static Engine *e = [] {
        auto *x = new Engine;
        if (QCoreApplication::instance())
            x->moveToThread(QCoreApplication::instance()->thread());
        return x;
    }();
    return *e;
}

QString Engine::libraryPath() const
{
    if (QB_TEST_ENV_SET("QB_AI_ENGINE_LIB")) {
        const QString f = QB_TEST_ENV("QB_AI_ENGINE_LIB");
        return QFileInfo::exists(f) ? QFileInfo(f).absoluteFilePath() : QString();
    }
    const PackageState p = package(aiEngineId());
    if (!p.usable())
        return QString();
#if defined(Q_OS_WIN)
    const QString f = engineLibDir(p) + QLatin1Char('/') + QLatin1String(QBAI_LIBRARY_WINDOWS);
#elif defined(Q_OS_ANDROID)
    const QString f = engineLibDir(p) + QLatin1Char('/') + QLatin1String(QBAI_LIBRARY_ANDROID);
#else
    const QString f = engineLibDir(p) + QLatin1Char('/') + QLatin1String(QBAI_LIBRARY_LINUX);
#endif
    return QFileInfo::exists(f) ? f : QString();
}

bool Engine::ensureLoaded(QString *error)
{
    // 0.100.0 (STF4): with QB_TIMING, the time of the wait for this lock (another thread loading the engine) and of the steps
    QElapsedTimer lockTime;
    if (timing::enabled())
        lockTime.start();
    QMutexLocker g(&m_mutex);
    if (m_api) {
        if (timing::enabled() && lockTime.elapsed() >= 5)
            timing::print(QStringLiteral("ai engine lock %1 ms: %2 (another thread was loading the engine)")
                              .arg(lockTime.elapsed())
                              .arg(QLatin1String(timing::threadName())));
        return true;
    }
    timing::Laps laps;
    struct PrintAtEnd {
        timing::Laps &laps;
        ~PrintAtEnd() { laps.print(QStringLiteral("ai engine load (%1)").arg(QLatin1String(timing::threadName()))); }
    } printAtEnd{laps};
    auto failed = [&](const QString &why) {
        m_error = why;
        if (error)
            *error = why;
        return false;
    };
    const QString path = libraryPath();
    if (path.isEmpty())
        return failed(QCoreApplication::translate("qb::ai", "The AI engine is not installed."));
    const QStringList foreign = foreignEngineLibraries(path);
    laps.lap("package");
    if (!foreign.isEmpty())
        return failed(QCoreApplication::translate("qb::ai", "An add-on has loaded a speech engine of its own (%1). Restart "
                                                            "Quillbinder, or update that add-on, to use the AI engine.")
                          .arg(foreign.join(QLatin1String(", "))));
    if (const int ms = QB_TEST_ENV("QB_AI_ENGINE_LOAD_MS").toInt())   // tests (STF4b): an engine that takes long to load
        QThread::msleep(ms);
#if defined(Q_OS_WIN)
    qb::win::loadWithOwnFolder(path);   // Windows 0.100.0: ggml, whisper.cpp and qwentts.cpp lie beside qbai.dll (core/WinDll.h)
#elif defined(Q_OS_ANDROID)
    preloadEngineParts(path, {QStringLiteral("libggml-base.so"), QStringLiteral("libggml.so"), QStringLiteral("libwhisper.so"),
                              QStringLiteral("libqwentts.so"), QStringLiteral("libsonic.so")});
#endif
    auto *lib = new QLibrary(path);
    const bool libraryLoaded = lib->load();
    laps.lap("library");
    if (!libraryLoaded) {
        const QString why = lib->errorString();
        delete lib;
        return failed(QCoreApplication::translate("qb::ai", "The AI engine could not be loaded: %1").arg(why));
    }
    auto get = reinterpret_cast<qbai_get_api_fn>(lib->resolve("qbai_get_api"));
    // version 1 is enough for the program; a tool that wants version 2's functions asks for it (apiFor)
    const qbai_api *api = get ? get(1) : nullptr;
    if (!api || api->version < 1 || api->size < int(QBAI_API_V1_SIZE)) {
        lib->unload();
        delete lib;
        return failed(QCoreApplication::translate("qb::ai", "The installed AI engine is older than this version of Quillbinder "
                                                            "needs. Install the engine again from the settings page."));
    }
    m_lib = lib;
    m_api = api;
    m_loadedFrom = path;
    m_error.clear();
    m_api->set_threads(modelmem::ModelMemory::instance().aiThreads());   // (the engine loads its compute modules here)
    laps.lap("compute modules");
    g.unlock();
    QMetaObject::invokeMethod(this, [this] { emit stateChanged(); }, Qt::QueuedConnection);
    return true;
}

const qbai_api *Engine::apiFor(int version)
{
    if (!ensureLoaded())
        return nullptr;
    auto get = reinterpret_cast<qbai_get_api_fn>(m_lib->resolve("qbai_get_api"));
    return get ? get(version) : nullptr;
}

QString Engine::version() const
{
    return m_api ? QString::fromUtf8(m_api->engine_version()) : QString();
}

QList<Device> Engine::devices(bool refresh)
{
    QList<Device> out;
    if (!m_api)
        return out;
    QElapsedTimer t;
    if (timing::enabled())
        t.start();
    const int n = m_api->device_count(refresh ? 1 : 0);
    QSet<QString> names;
    for (int i = 0; i < n; ++i) {
        qbai_device d{};
        if (m_api->device_get(i, &d) != QBAI_OK)
            continue;
        Device e;
        e.index = d.index;
        e.gpu = d.type != QBAI_DEVICE_CPU;
        e.integrated = d.type == QBAI_DEVICE_IGPU;
        e.id = QString::fromUtf8(d.id);
        e.name = QString::fromUtf8(d.name).trimmed();
        if (e.name.isEmpty())
            e.name = e.id;
        if (!e.gpu)
            e.name = QCoreApplication::translate("qb::ai", "Processor (CPU)");
        else if (names.contains(e.name))
            e.name += QStringLiteral(" #%1").arg(e.index);   // two cards of one kind
        names.insert(e.name);
        e.free = d.memory_free;
        e.total = d.memory_total;
        out << e;
    }
    {
        QMutexLocker k(&m_knownLock);   // (STF4b) what the window's thread shows
        m_known = out;
        m_knownValid = true;
    }
    if (timing::enabled())
        timing::print(QStringLiteral("ai devices %1 ms: %2, %3, %4 device(s)")
                          .arg(t.elapsed())
                          .arg(refresh ? QStringLiteral("read anew") : QStringLiteral("as known"), QLatin1String(timing::threadName()))
                          .arg(out.size()));
    auto *mm = &modelmem::ModelMemory::instance();
    for (const Device &d : out)
        if (d.gpu && d.total > 0)
            onThreadOf(mm, "reportDeviceMemory", [mm, d] { mm->reportDeviceMemory(d.where(), d.total, d.free); });
    return out;
}

void Engine::applyThreads()
{
    if (m_api)
        m_api->set_threads(modelmem::ModelMemory::instance().aiThreads());
}

void Engine::packageChanged()
{
    if (m_api)
        m_restartNeeded = true;
    else
        m_prepareDone = false;   // (STF4b) not loaded yet: the next prepare() tries the new package
    emit stateChanged();
}

// ---- 0.100.0 (STF4b): the engine's load and its devices in a work thread

void Engine::prepare()
{
    if (m_preparing || isPrepared())
        return;
    m_preparing = true;
    QThread *t = QThread::create([this] {
        if (ensureLoaded())
            devices(true);
    });
    t->setObjectName(QStringLiteral("ai-engine-prepare"));
    m_prepareThread = t;
    connect(t, &QThread::finished, this, [this, t] {
        t->deleteLater();
        m_preparing = false;
        m_prepareDone = true;
        emit prepared();
        emit stateChanged();
    });
    t->start();
}

// 0.100.0 (STF4c): at quit
void Engine::shutdown(int timeoutMs)
{
    if (!m_prepareThread)
        return;
    QElapsedTimer t;
    t.start();
    while (m_prepareThread && !m_prepareThread->wait(10)) {
        if (QCoreApplication::instance())
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        if (t.elapsed() > timeoutMs)
            return;   // given up: it ends with the process
    }
    QCoreApplication::sendPostedEvents(this);   // its end: prepared()
}

bool Engine::isPrepared() const
{
    return m_prepareDone || (m_api && devicesKnown());
}

QList<Device> Engine::knownDevices() const
{
    QMutexLocker k(&m_knownLock);
    return m_known;
}

bool Engine::devicesKnown() const
{
    QMutexLocker k(&m_knownLock);
    return m_knownValid;
}

void Engine::unloadForTests()
{
    QMutexLocker g(&m_mutex);
    if (m_lib) {
        m_lib->unload();
        delete m_lib;
    }
    m_lib = nullptr;
    m_api = nullptr;
    m_loadedFrom.clear();
    m_restartNeeded = false;
    m_prepareDone = false;
    QMutexLocker k(&m_knownLock);
    m_known.clear();
    m_knownValid = false;
}

// ------------------------------------------------------------------ a model

Model::Model(const QString &id, modelmem::ModelMemory *memory, QObject *parent)
    : QObject(parent), m_id(id), m_memory(memory ? memory : &modelmem::ModelMemory::instance()),
      m_guard(std::make_shared<modelmem::UnloadGuard<Model>>())
{
    m_guard->object = this;
}

Model::~Model()
{
    {
        // (STF4c) an unload of the registry's work thread that runs now ends first; a later one does not reach this object
        QMutexLocker g(&m_guard->lock);
        m_guard->object = nullptr;
    }
    unload();
}

Device Model::device() const
{
    QMutexLocker g(&m_infoLock);
    return m_device;
}

ModelFiles Model::files() const
{
    QMutexLocker g(&m_infoLock);
    return m_files;
}

qint64 Model::bytes() const
{
    QMutexLocker g(&m_infoLock);
    return m_bytes;
}

int Model::sampleRate() const
{
    QMutexLocker g(&m_infoLock);
    return m_loaded ? m_rate : 0;
}

bool Model::canCloneVoice() const
{
    QMutexLocker g(&m_infoLock);
    return m_loaded && m_clone;
}

QStringList Model::voices() const
{
    QMutexLocker g(&m_infoLock);
    return m_loaded ? m_voices : QStringList();
}

QStringList Model::languages() const
{
    QMutexLocker g(&m_infoLock);
    return m_loaded ? m_languages : QStringList();
}

void Model::freeModel()
{
    m_loaded = false;
    if (m_model) {
        if (const qbai_api *api = Engine::instance().api())
            api->unload(m_model);
        m_model = nullptr;
    }
    if (m_small) {
        if (const qbvoice_api *api = VoiceEngine::instance().api())
            api->unload(m_small);
        m_small = nullptr;
    }
}

bool Model::unloadIfIdle()
{
    if (const int ms = QB_TEST_ENV("QB_AI_UNLOAD_MS").toInt())   // tests (STF4c): a model that takes long to free
        QThread::msleep(ms);
    if (m_busy.load() > 0 || !m_lock.tryLock())
        return false;
    const bool had = m_model != nullptr || m_small != nullptr;
    freeModel();
    m_lock.unlock();
    if (had)
        QMetaObject::invokeMethod(this, [this] { emit loadedChanged(false); }, Qt::QueuedConnection);
    return true;
}

void Model::unload()
{
    m_lock.lock();
    const bool had = m_model != nullptr || m_small != nullptr;
    freeModel();
    m_lock.unlock();
    if (had) {
        auto *mm = m_memory;
        const QString id = m_id;
        onThreadOf(mm, "modelUnloaded", [mm, id] { mm->modelUnloaded(id); });
        emit loadedChanged(false);
    }
}

bool Model::load(const ModelFiles &files, const QString &deviceChoice, QString *error)
{
    auto failed = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    m_refused.store(false);
    if (files.kind == QBAI_TTS_POCKET || files.kind == QBAI_TTS_PHONON)
        return loadSmallVoice(files, error);
    Engine &engine = Engine::instance();
    QString why;
    if (!engine.ensureLoaded(&why))
        return failed(why);
    const qbai_api *api = engine.api();
    if (isLoaded()) {
        const ModelFiles had = this->files();
        if (had.model == files.model && had.extra == files.extra && had.kind == files.kind) {
            // 0.103.0 (item 215): it stays only when it is where the writer wants it now; until 0.102.0 it stayed on its device
            QMutexLocker g(&m_infoLock);
            // (0.104.0, item 233: a model on a graphics card is loaded again on the processor once the energy-saving mode is on)
            if ((m_choice == deviceChoice || m_device.choice() == deviceChoice) && !(m_device.gpu && power::savingActive())) {
                m_choice = deviceChoice;
                return true;
            }
        }
        unload();
    }
    const QList<Device> devices = engine.devices(true);
    const QByteArray model = QFile::encodeName(files.model), extra = QFile::encodeName(files.extra);
    qint64 bytes = files.memoryBytes;
    if (bytes <= 0)
        bytes = api->model_memory(files.kind, model.constData(), extra.isEmpty() ? nullptr : extra.constData(), 0);
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 252) "auto" on a tablet: the graphics chip only where it was measured faster for this model
    Device device = pickDevice(devices, deviceChoice == QLatin1String("auto") ? devicespeed::autoChoice(m_id, devices) : deviceChoice, bytes, &why);
#else
    Device device = pickDevice(devices, deviceChoice, bytes, &why);
#endif
    auto unloader = [guard = m_guard](const QString &) {   // (STF4c) may run in the registry's work thread
        QMutexLocker g(&guard->lock);
        return guard->object ? guard->object->unloadIfIdle() : true;
    };
    auto *mm = m_memory;
    const QString id = m_id, name = files.name.isEmpty() ? QFileInfo(files.model).completeBaseName() : files.name;
    // 0.100.0 (STF4b): from a work thread the models that must go are unloaded in the registry's work thread, and this thread
    // waits for their memory (ModelMemory::requestLoadFromWorker)
    auto request = [&](const Device &d) {
        if (QThread::currentThread() != mm->thread())
            return modelmem::ModelMemory::requestLoadFromWorker(mm, id, name, bytes, d.where(), unloader);
        return onThreadOf(mm, "requestLoad", [mm, id, name, bytes, d, unloader] { return mm->requestLoad(id, name, bytes, d.where(), unloader); });
    };
    const bool automatic = deviceChoice == QLatin1String("auto");
    const Device cpu = devices.isEmpty() ? Device() : devices.first();
    modelmem::Decision decision = request(device);
    if (!decision.allowed && automatic && device.gpu) {
        device = cpu;   // the card is refused by the memory rule: the computer's memory and the processor
        decision = request(device);
    }
    if (!decision.allowed) {
        m_refused.store(true);
        return failed(decision.reason);
    }
    auto tryLoad = [&](const Device &d) -> qbai_model * {
        qbai_load_params p{};
        p.size = int(sizeof p);
        p.kind = files.kind;
        p.model_path = model.constData();
        p.extra_path = extra.isEmpty() ? nullptr : extra.constData();
        p.device = d.index;
        p.threads = 0;
        return api->load(&p);
    };
    m_busy.fetch_add(1);
    qbai_model *loaded = tryLoad(device);
    if (!loaded && automatic && device.gpu) {
        // the card did not take it after all (its driver's memory): once more on the processor
        onThreadOf(mm, "cancelLoad", [mm, id] { mm->cancelLoad(id); });
        device = cpu;
        decision = request(device);
        if (decision.allowed)
            loaded = tryLoad(device);
    }
    m_busy.fetch_sub(1);
    if (!loaded) {
        if (!decision.allowed) {
            m_refused.store(true);
            return failed(decision.reason);
        }
        const QString text = QString::fromUtf8(api->last_error());   // the engine's error of this thread
        onThreadOf(mm, "cancelLoad", [mm, id] { mm->cancelLoad(id); });
        return failed(QCoreApplication::translate("qb::ai", "The model \"%1\" could not be loaded: %2").arg(name, text));
    }
    // the facts, read once (later readers never wait for a job)
    qbai_model_info info{};
    info.size = int(sizeof info);
    const bool haveInfo = api->model_info(loaded, &info) == QBAI_OK;
    QStringList voices, languages;
    for (int i = 0; const char *v = api->voice_name(loaded, i); ++i)
        voices << QString::fromUtf8(v);
    for (int i = 0; const char *l = api->language_name(loaded, i); ++i)
        languages << QString::fromUtf8(l);
    {
        QMutexLocker g(&m_lock);
        m_model = loaded;
        QMutexLocker f(&m_infoLock);
        m_device = device;
        m_choice = deviceChoice;
        m_files = files;
        m_bytes = bytes;
        m_rate = haveInfo ? info.sample_rate : 0;
        m_clone = haveInfo && info.voice_clone != 0;
        m_voices = voices;
        m_languages = languages;
        m_loaded = true;
    }
    onThreadOf(mm, "modelLoaded", [mm, id, unloader] { mm->modelLoaded(id, unloader); });
    emit loadedChanged(true);
    return true;
}

// 0.102.0: the small voices run on the processor only, in libqbvoice of the package "voice-engine"; they register with ModelMemory
// like every other model (the memory figure is the catalog's).
bool Model::loadSmallVoice(const ModelFiles &files, QString *error)
{
    auto failed = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    VoiceEngine &ve = VoiceEngine::instance();
    QString why;
    if (!ve.ensureLoaded(&why))
        return failed(why);
    if (isLoaded()) {
        const ModelFiles had = this->files();
        if (had.model == files.model && had.extra == files.extra && had.kind == files.kind)
            return true;
        unload();
    }
    const qbvoice_api *api = ve.api();
    const qint64 bytes = files.memoryBytes > 0 ? files.memoryBytes : qint64(600) * 1024 * 1024;
    auto unloader = [guard = m_guard](const QString &) {   // (STF4c) may run in the registry's work thread
        QMutexLocker g(&guard->lock);
        return guard->object ? guard->object->unloadIfIdle() : true;
    };
    auto *mm = m_memory;
    const QString id = m_id, name = files.name.isEmpty() ? QFileInfo(files.model).completeBaseName() : files.name;
    Device cpu;
    cpu.id = QStringLiteral("CPU");
    cpu.name = QCoreApplication::translate("qb::ai", "Processor (CPU)");
    modelmem::Decision decision = QThread::currentThread() != mm->thread()
        ? modelmem::ModelMemory::requestLoadFromWorker(mm, id, name, bytes, cpu.where(), unloader)   // STF4b
        : mm->requestLoad(id, name, bytes, cpu.where(), unloader);
    if (!decision.allowed) {
        m_refused.store(true);
        return failed(decision.reason);
    }
    const QByteArray dir = QFile::encodeName(QFileInfo(files.model).absolutePath()), language = files.language.toUtf8();
    qbvoice_load_params p{};
    p.size = int(sizeof p);
    p.family = files.kind == QBAI_TTS_PHONON ? "phonon" : "pocket";
    p.dir = dir.constData();
    p.language = language.constData();
    p.threads = modelmem::ModelMemory::instance().aiThreads();
    m_busy.fetch_add(1);
    qbvoice_model *loaded = api->load(&p);
    m_busy.fetch_sub(1);
    if (!loaded) {
        const QString text = QString::fromUtf8(api->last_error());
        onThreadOf(mm, "cancelLoad", [mm, id] { mm->cancelLoad(id); });
        return failed(QCoreApplication::translate("qb::ai", "The model \"%1\" could not be loaded: %2").arg(name, text));
    }
    qbvoice_model_info info{};
    info.size = int(sizeof info);
    const bool haveInfo = api->model_info(loaded, &info) == QBVOICE_OK;
    QStringList voiceNames;
    for (int i = 0; const char *v = api->voice_name(loaded, i); ++i)
        voiceNames << QString::fromUtf8(v);
    {
        QMutexLocker g(&m_lock);
        m_small = loaded;
        QMutexLocker f(&m_infoLock);
        m_device = cpu;
        m_files = files;
        m_bytes = bytes;
        m_rate = haveInfo ? info.sample_rate : 24000;
        m_clone = false;
        m_voices = voiceNames;
        m_languages = {files.language};
        m_loaded = true;
    }
    onThreadOf(mm, "modelLoaded", [mm, id, unloader] { mm->modelLoaded(id, unloader); });
    emit loadedChanged(true);
    return true;
}

namespace {

struct Busy {
    std::atomic<int> &n;
    explicit Busy(std::atomic<int> &c) : n(c) { n.fetch_add(1); }
    ~Busy() { n.fetch_sub(1); }
};

struct SynthCall {
    const std::function<bool(const float *, qint64)> *chunk = nullptr;
    const std::atomic_bool *cancel = nullptr;
};

int synthChunk(const float *pcm, int64_t samples, void *user)
{
    auto *c = static_cast<SynthCall *>(user);
    if (c->cancel && c->cancel->load())
        return 0;
    return (*c->chunk)(pcm, qint64(samples)) ? 1 : 0;
}

int synthCancel(void *user)
{
    auto *c = static_cast<SynthCall *>(user);
    return c->cancel && c->cancel->load() ? 1 : 0;
}

struct AsrCall {
    const std::function<void(const QString &, qint64, qint64)> *segment = nullptr;
    const std::atomic_bool *cancel = nullptr;
};

void asrSegment(const char *text, int64_t from, int64_t to, void *user)
{
    auto *c = static_cast<AsrCall *>(user);
    if (c->segment && *c->segment)
        (*c->segment)(QString::fromUtf8(text), qint64(from), qint64(to));
}

int asrCancel(void *user)
{
    auto *c = static_cast<AsrCall *>(user);
    return c->cancel && c->cancel->load() ? 1 : 0;
}

} // namespace

bool Model::synthesize(const QString &text, const QString &language, const Voice &voice,
                       const std::function<bool(const float *, qint64)> &chunk, const std::atomic_bool *cancel,
                       QVector<float> *pcm, QString *error, const SynthOptions &options)
{
    if (files().kind == QBAI_TTS_POCKET || files().kind == QBAI_TTS_PHONON)
        return synthesizeSmallVoice(text, voice, chunk, cancel, pcm, error, options);
    Busy busy(m_busy);   // from here ModelMemory's request to unload is refused
    const qbai_api *api = Engine::instance().api();
    auto *mm = m_memory;
    const QString id = m_id;
    auto notLoaded = [error] {
        if (error)
            *error = QCoreApplication::translate("qb::ai", "The model is not loaded.");
        return false;
    };
    if (!isLoaded() || !api)
        return notLoaded();
    onThreadOf(mm, "modelUsed", [mm, id] { mm->modelUsed(id); });   // before the lock: the main thread may wait for it
    const QByteArray t = text.toUtf8(), lang = language.toUtf8(), preset = voice.preset.toUtf8(),
                     clipText = voice.clipText.toUtf8(), instruct = voice.instruct.toUtf8();
    qbai_voice v{};
    v.size = int(sizeof v);
    v.preset = preset.isEmpty() ? nullptr : preset.constData();
    v.clip = voice.clip.isEmpty() ? nullptr : voice.clip.constData();
    v.clip_samples = voice.clip.size();
    v.clip_rate = voice.clipRate;
    v.clip_text = clipText.isEmpty() ? nullptr : clipText.constData();
    v.instruct = instruct.isEmpty() ? nullptr : instruct.constData();
    // 0.103.0 (item 206): the sentence is always asked for in pieces. An engine package before 1.2 decodes a sentence that is asked
    // for whole several times over (a minute instead of seconds on a processor) and cannot be stopped meanwhile.
    QVector<float> whole;
    const std::function<bool(const float *, qint64)> collect = [&whole](const float *samples, qint64 count) {
        const qsizetype at = whole.size();
        whole.resize(at + count);
        std::memcpy(whole.data() + at, samples, size_t(count) * sizeof(float));
        return true;
    };
    // (Android 0.106.0, item 252) the samples made, for the measurement of the device
    qint64 made = 0;
    const std::function<bool(const float *, qint64)> &inner = chunk ? chunk : collect;
    const std::function<bool(const float *, qint64)> counting = [&inner, &made](const float *samples, qint64 count) {
        made += count;
        return inner(samples, count);
    };
    SynthCall call;
    call.chunk = &counting;
    call.cancel = cancel;
    qbai_synth_params p{};
    p.size = int(sizeof p);
    p.text = t.constData();
    p.language = lang.isEmpty() ? nullptr : lang.constData();
    p.voice = &v;
    p.seed = options.seed >= 0 ? options.seed : -1;
    p.temperature = options.temperature > 0 ? float(options.temperature) : 0.0f;   // version 3: an older engine does not read it
    p.chunk = synthChunk;
    p.cancel = synthCancel;
    p.user = &call;
    qbai_pcm out{};
    int rc = QBAI_ERROR;
    QElapsedTimer took;
    took.start();
    {
        QMutexLocker g(&m_lock);
        if (!m_model)
            return notLoaded();
        rc = api->synthesize(m_model, &p, &out);
    }
#ifdef Q_OS_ANDROID
    if (rc == QBAI_OK && sampleRate() > 0)
        devicespeed::record(id, device().where(), double(made) / sampleRate(), took.elapsed());
#endif
    onThreadOf(mm, "modelUsed", [mm, id] { mm->modelUsed(id); });
    if (rc != QBAI_OK) {
        api->free_pcm(&out);
        if (error)
            *error = rc == QBAI_CANCELLED ? QCoreApplication::translate("qb::ai", "Stopped.") : QString::fromUtf8(api->last_error());
        return false;
    }
    if (pcm)
        *pcm = whole;
    api->free_pcm(&out);
    return true;
}

bool Model::synthesizeSmallVoice(const QString &text, const Voice &voice, const std::function<bool(const float *, qint64)> &chunk,
                                 const std::atomic_bool *cancel, QVector<float> *pcm, QString *error, const SynthOptions &options)
{
    Busy busy(m_busy);   // from here ModelMemory's request to unload is refused
    const qbvoice_api *api = VoiceEngine::instance().api();
    auto *mm = m_memory;
    const QString id = m_id;
    auto notLoaded = [error] {
        if (error)
            *error = QCoreApplication::translate("qb::ai", "The model is not loaded.");
        return false;
    };
    if (!isLoaded() || !api)
        return notLoaded();
    onThreadOf(mm, "modelUsed", [mm, id] { mm->modelUsed(id); });   // before the lock: the main thread may wait for it
    const QByteArray t = text.toUtf8(), v = voice.preset.toUtf8();
    SynthCall call;
    call.chunk = &chunk;
    call.cancel = cancel;
    qbvoice_synth_params p{};
    p.size = int(sizeof p);
    p.text = t.constData();
    p.voice = v.isEmpty() ? nullptr : v.constData();
    // the writer's liveliness is kept as a temperature of Qwen3-TTS, whose own is 0.9: the small voices get it in relation to theirs
    p.liveliness = options.temperature > 0 ? float(options.temperature / 0.9) : 1.0f;
    p.seed = options.seed >= 0 ? options.seed : -1;
    p.chunk = chunk ? synthChunk : nullptr;
    p.cancel = synthCancel;
    p.user = &call;
    qbvoice_pcm out{};
    int rc = QBVOICE_ERROR;
    {
        QMutexLocker g(&m_lock);
        if (!m_small)
            return notLoaded();
        rc = api->synthesize(m_small, &p, &out);
    }
    onThreadOf(mm, "modelUsed", [mm, id] { mm->modelUsed(id); });
    if (rc != QBVOICE_OK) {
        api->free_pcm(&out);
        if (error)
            *error = rc == QBVOICE_CANCELLED ? QCoreApplication::translate("qb::ai", "Stopped.") : QString::fromUtf8(api->last_error());
        return false;
    }
    if (pcm) {
        pcm->resize(int(out.count));
        if (out.count > 0)
            std::memcpy(pcm->data(), out.samples, size_t(out.count) * sizeof(float));
    }
    api->free_pcm(&out);
    return true;
}

bool Model::transcribe(const QVector<float> &pcm16k, const QString &language, bool translate,
                       const std::function<void(const QString &, qint64, qint64)> &segment, const std::atomic_bool *cancel,
                       QString *text, QString *error)
{
    Busy busy(m_busy);
    const qbai_api *api = Engine::instance().api();
    auto *mm = m_memory;
    const QString id = m_id;
    auto notLoaded = [error] {
        if (error)
            *error = QCoreApplication::translate("qb::ai", "The model is not loaded.");
        return false;
    };
    if (!isLoaded() || !api)
        return notLoaded();
    onThreadOf(mm, "modelUsed", [mm, id] { mm->modelUsed(id); });
    const QByteArray lang = language.isEmpty() ? QByteArray("auto") : language.toUtf8();
    AsrCall call;
    call.segment = &segment;
    call.cancel = cancel;
    qbai_transcribe_params p{};
    p.size = int(sizeof p);
    p.language = lang.constData();
    p.translate = translate ? 1 : 0;
    p.segment = asrSegment;
    p.cancel = asrCancel;
    p.user = &call;
    char *out = nullptr;
    int rc = QBAI_ERROR;
    QElapsedTimer took;
    took.start();
    {
        QMutexLocker g(&m_lock);
        if (!m_model)
            return notLoaded();
        rc = api->transcribe(m_model, pcm16k.constData(), pcm16k.size(), &p, &out);
    }
#ifdef Q_OS_ANDROID
    if (rc == QBAI_OK)   // (Android 0.106.0, item 252) the measurement of the device
        devicespeed::record(id, device().where(), double(pcm16k.size()) / 16000.0, took.elapsed());
#endif
    onThreadOf(mm, "modelUsed", [mm, id] { mm->modelUsed(id); });
    if (rc != QBAI_OK) {
        api->free_text(out);
        if (error)
            *error = rc == QBAI_CANCELLED ? QCoreApplication::translate("qb::ai", "Stopped.") : QString::fromUtf8(api->last_error());
        return false;
    }
    if (text)
        *text = QString::fromUtf8(out ? out : "").trimmed();
    api->free_text(out);
    return true;
}

bool stretch(const QVector<float> &in, int rate, double speed, QVector<float> *out, QString *error)
{
    return stretch(in, rate, speed, 1.0, out, error);
}

bool stretch(const QVector<float> &in, int rate, double speed, double pitch, QVector<float> *out, QString *error)
{
    Engine &engine = Engine::instance();
    QString why;
    if (!engine.ensureLoaded(&why)) {
        if (error)
            *error = why;
        return false;
    }
    const qbai_api *api = engine.api();
    qbai_pcm pcm{};
    int rc;
    if (qFuzzyCompare(pitch, 1.0)) {
        rc = api->stretch(in.constData(), in.size(), rate, float(speed), &pcm);
    } else {
        const qbai_api *v3 = engine.apiFor(3);
        if (!v3 || v3->size < int(sizeof(qbai_api)) || !v3->stretch_pitch) {
            if (error)
                *error = QCoreApplication::translate("qb::ai", "The installed AI engine cannot change the pitch; install its newest version.");
            return false;
        }
        rc = v3->stretch_pitch(in.constData(), in.size(), rate, float(speed), float(pitch), &pcm);
    }
    if (rc != QBAI_OK) {
        if (error)
            *error = QString::fromUtf8(api->last_error());
        api->free_pcm(&pcm);
        return false;
    }
    if (out) {
        out->resize(int(pcm.count));
        if (pcm.count > 0)
            std::memcpy(out->data(), pcm.samples, size_t(pcm.count) * sizeof(float));
    }
    api->free_pcm(&pcm);
    return true;
}

} // namespace ai
} // namespace qb
