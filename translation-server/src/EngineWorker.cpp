#include "EngineWorker.h"

#include "core/ModelMemory.h"
#include "core/WinDll.h"
#include "core/translation/Wire.h"
#include "tools/QbAi.h"

#include <QFile>
#include <QLibrary>
#include <QVector>

namespace qbts {

// Lives in the worker's thread and is the only one that calls the engine.
class Runner : public QObject
{
    Q_OBJECT
public:
    explicit Runner(const QString &library) : m_library(library) {}
    ~Runner() override { unload(); }

public slots:
    void probe()
    {
        qb::modelmem::ModelMemory::lowerThreadPriority();   // (whoever works at this computer comes first)
        qb::win::loadWithOwnFolder(m_library);   // (ggml and llama.cpp lie beside qbai.dll: core/WinDll.h)
        QLibrary lib(m_library);
        lib.setLoadHints(QLibrary::ResolveAllSymbolsHint);
        const auto get = lib.load() ? reinterpret_cast<qbai_get_api_fn>(lib.resolve("qbai_get_api")) : nullptr;
        m_api = get ? get(4) : nullptr;
        if (!m_api) {
            emit probed({}, lib.errorString().isEmpty() ? QStringLiteral("the engine is too old") : lib.errorString());
            return;
        }
        m_api->set_threads(qMax(1, QThread::idealThreadCount() * 3 / 4));
        emit probed(devices(), QString());
    }

    void load(int number, const QString &path, const QString &choice)
    {
        unload();
        if (!m_api)
            return emit loaded(number, false, QString(), false, QStringLiteral("the engine could not be loaded"));
        m_path = QFile::encodeName(path);
        const QList<qb::ai::Device> all = devices();
        const qint64 bytes = m_api->model_memory(QBAI_LANGUAGE, m_path.constData(), nullptr, 0);
        qb::ai::Device d = qb::ai::pickDevice(all, choice, bytes);
        m_model = open(d);
        if (!m_model && d.gpu && choice == QLatin1String("auto") && !all.isEmpty()) {   // (the card did not take it after all)
            d = all.first();
            m_model = open(d);
        }
        emit loaded(number, m_model != nullptr, d.name, !d.gpu, m_model ? QString() : QString::fromUtf8(m_api->last_error()));
    }

    void unload()
    {
        if (m_model)
            m_api->unload(m_model);
        m_model = nullptr;
    }

    void answer(const qbts::Question &q)
    {
        if (!m_model)
            return emit answered(q.key, {}, qb::translation::fail::engine(), QString());
        QVector<const char *> banned;
        for (const QByteArray &b : q.banned)
            banned << b.constData();
        banned << nullptr;
        struct Call {
            std::atomic_bool *stop;
            QStringList answers;
        } call{q.stop.get(), {}};
        qbai_answer_params p{};
        p.size = int(sizeof p);
        p.text = q.text.constData();
        p.begin = q.begin.isEmpty() ? nullptr : q.begin.constData();
        p.max_tokens = q.maxPieces;
        p.lines = q.lines;
        p.choices = q.choices;
        p.banned = banned.constData();
        p.cancel = [](void *user) { return static_cast<Call *>(user)->stop->load() ? 1 : 0; };
        p.answer = [](int, const char *text, void *user) { static_cast<Call *>(user)->answers << QString::fromUtf8(text); };
        p.user = &call;
        const int status = m_api->answer(m_model, &p);
        if (status == QBAI_OK)
            emit answered(q.key, call.answers, QString(), QString());
        else if (status == QBAI_CANCELLED)
            emit answered(q.key, {}, QStringLiteral("STOPPED"), QString());
        else
            emit answered(q.key, {}, status == QBAI_BAD_ARGS ? qb::translation::fail::tooLong() : qb::translation::fail::engine(),
                          QString::fromUtf8(m_api->last_error()));
    }

signals:
    void probed(const QList<qb::ai::Device> &devices, const QString &error);
    void loaded(int number, bool ok, const QString &deviceName, bool processor, const QString &error);
    void answered(quint64 key, const QStringList &answers, const QString &code, const QString &error);

private:
    QList<qb::ai::Device> devices() const
    {
        QList<qb::ai::Device> out;
        const int n = m_api->device_count(1);
        for (int i = 0; i < n; ++i) {
            qbai_device d{};
            if (m_api->device_get(i, &d) != QBAI_OK)
                continue;
            qb::ai::Device o;
            o.index = d.index;
            o.gpu = d.type != QBAI_DEVICE_CPU;
            o.integrated = d.type == QBAI_DEVICE_IGPU;
            o.id = QString::fromUtf8(d.id);
            o.name = QString::fromUtf8(d.name);
            o.free = d.memory_free;
            o.total = d.memory_total;
            out << o;
        }
        return out;
    }
    qbai_model *open(const qb::ai::Device &d) const
    {
        qbai_load_params p{};
        p.size = int(sizeof p);
        p.kind = QBAI_LANGUAGE;
        p.model_path = m_path.constData();
        p.device = d.index;
        return m_api->load(&p);
    }

    QString m_library;
    QByteArray m_path;
    const qbai_api *m_api = nullptr;
    qbai_model *m_model = nullptr;
};

EngineWorker::EngineWorker(const QString &library, QObject *parent)
    : Worker(parent)
{
    qRegisterMetaType<qbts::Question>();
    qRegisterMetaType<QList<qb::ai::Device>>();
    m_runner = new Runner(library);
    m_runner->moveToThread(&m_thread);
    m_thread.setObjectName(QStringLiteral("model"));
    connect(&m_thread, &QThread::finished, m_runner, &QObject::deleteLater);
    connect(m_runner, &Runner::probed, this, [this](const QList<qb::ai::Device> &devices, const QString &error) {
        m_devices = devices;
        m_known = true;
        if (!error.isEmpty()) {
            m_problem = error;
            setState(State::Problem);
        }
        emit devicesKnown();
    });
    connect(m_runner, &Runner::loaded, this, [this](int number, bool ok, const QString &device, bool processor, const QString &error) {
        if (number != m_loads)
            return;   // (another model or device was chosen meanwhile)
        m_problem = error;
        if (ok) {
            m_deviceName = device;
            m_onProcessor = processor;
        }
        setState(ok ? State::Ready : State::Problem);
        restartRest();
    });
    connect(m_runner, &Runner::answered, this, [this](quint64 key, const QStringList &answers, const QString &code, const QString &error) {
        m_busy = false;
        if (!error.isEmpty())
            m_problem = error;
        restartRest();
        emit answered(key, answers, code);
    });
    m_rest.setSingleShot(true);
    m_rest.setInterval(10 * 60000);
    connect(&m_rest, &QTimer::timeout, this, &EngineWorker::rest);
    m_thread.start();
    QMetaObject::invokeMethod(m_runner, &Runner::probe);
}

EngineWorker::~EngineWorker()
{
    if (m_stop)
        *m_stop = true;
    m_thread.quit();
    m_thread.wait();
}

void EngineWorker::setState(State s)
{
    if (s == m_state)
        return;
    m_state = s;
    emit stateChanged();
}

void EngineWorker::setModel(const Model &model)
{
    if (model.id == m_model.id && model.path == m_model.path)
        return;
    m_model = model;
    const bool awake = m_state == State::Ready || m_state == State::Loading;
    ++m_loads;
    QMetaObject::invokeMethod(m_runner, &Runner::unload);
    m_problem.clear();
    m_state = model.path.isEmpty() ? State::NoModel : State::Resting;
    emit stateChanged();
    if (awake)
        wake();
}

void EngineWorker::setDevice(const QString &choice)
{
    if (choice == m_choice)
        return;
    m_choice = choice;
    m_deviceName.clear();
    if (m_state == State::Ready || m_state == State::Loading || m_state == State::Problem)
        load();
}

void EngineWorker::setRestMinutes(int minutes)
{
    m_rest.setInterval(minutes > 0 ? minutes * 60000 : 0);
    restartRest();
}

void EngineWorker::restartRest()
{
    if (m_rest.interval() > 0 && m_state == State::Ready && !m_busy)
        m_rest.start();
    else
        m_rest.stop();
}

void EngineWorker::load()
{
    setState(State::Loading);
    QMetaObject::invokeMethod(m_runner, [r = m_runner, n = ++m_loads, path = m_model.path, choice = m_choice] { r->load(n, path, choice); });
}

void EngineWorker::wake()
{
    if (m_model.path.isEmpty())
        return;
    if (m_state == State::Resting || m_state == State::Problem)
        load();
    else
        restartRest();
}

void EngineWorker::rest()
{
    if (m_state != State::Ready || m_busy)
        return;
    QMetaObject::invokeMethod(m_runner, &Runner::unload);
    setState(State::Resting);
}

void EngineWorker::ask(const Question &q)
{
    wake();
    m_busy = true;
    m_stop = q.stop;
    m_rest.stop();
    QMetaObject::invokeMethod(m_runner, [r = m_runner, q] { r->answer(q); });   // (after a load that is under way)
}

} // namespace qbts

#include "EngineWorker.moc"
