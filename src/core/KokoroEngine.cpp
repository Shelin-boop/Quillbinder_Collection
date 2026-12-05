#include "core/KokoroEngine.h"

#include "core/AiEngine.h"
#include "core/TestSwitches.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QMutexLocker>

namespace qb {
namespace ai {

QString kokoroEngineId() { return QStringLiteral("kokoro-engine"); }

namespace {

QString libDir(const PackageState &p) { return p.dir + QStringLiteral("/engine/lib"); }

} // namespace

QString kokoroLibrary()
{
    if (QB_TEST_ENV_SET("QB_KOKORO_ENGINE_LIB")) {
        const QString f = QB_TEST_ENV("QB_KOKORO_ENGINE_LIB");
        return QFileInfo::exists(f) ? QFileInfo(f).absoluteFilePath() : QString();
    }
    const PackageState p = package(kokoroEngineId());
    if (!p.usable())
        return QString();
#if defined(Q_OS_WIN)
    const QString f = libDir(p) + QLatin1Char('/') + QLatin1String(QBKOKORO_LIBRARY_WINDOWS);
#elif defined(Q_OS_ANDROID)
    const QString f = libDir(p) + QLatin1Char('/') + QLatin1String(QBKOKORO_LIBRARY_ANDROID);
#else
    const QString f = libDir(p) + QLatin1Char('/') + QLatin1String(QBKOKORO_LIBRARY_LINUX);
#endif
    return QFileInfo::exists(f) ? f : QString();
}

QString kokoroEspeakData()
{
    if (QB_TEST_ENV_SET("QB_KOKORO_ESPEAK_DATA")) {
        const QString d = QB_TEST_ENV("QB_KOKORO_ESPEAK_DATA");
        return QFileInfo(d).isDir() ? QFileInfo(d).absoluteFilePath() : QString();
    }
    const PackageState p = package(kokoroEngineId());
    if (!p.usable())
        return QString();
    const QString d = p.dir + QStringLiteral("/engine/espeak-ng-data");
    return QFileInfo(d).isDir() ? d : QString();
}

QString kokoroOnnxRuntime()
{
    if (QB_TEST_ENV_SET("QB_KOKORO_ORT_LIB")) {
        const QString f = QB_TEST_ENV("QB_KOKORO_ORT_LIB");
        return QFileInfo::exists(f) ? QFileInfo(f).absoluteFilePath() : QString();
    }
    const PackageState p = package(kokoroEngineId());
    if (p.usable()) {
#if defined(Q_OS_WIN)
        const QString f = libDir(p) + QStringLiteral("/onnxruntime.dll");
        if (QFileInfo::exists(f))
            return f;
#elif defined(Q_OS_ANDROID)
        const QString f = libDir(p) + QStringLiteral("/libonnxruntime.so");   // (Android 0.100.0: the AAR's library)
        if (QFileInfo::exists(f))
            return f;
#else
        const QDir dir(libDir(p));
        const QStringList found = dir.entryList({QStringLiteral("libonnxruntime.so.1*")}, QDir::Files, QDir::Name);
        if (!found.isEmpty())
            return dir.filePath(found.first());
#endif
    }
    return onnxRuntimeLibrary();   // the Handwriting engine's, when it is installed
}

bool kokoroEngineUsable(QString *why)
{
    auto no = [&](const QString &text) {
        if (why)
            *why = text;
        return false;
    };
    if (kokoroLibrary().isEmpty())
        return no(QCoreApplication::translate("qb::ai", "The Kokoro engine is not installed."));
    if (kokoroEspeakData().isEmpty() || kokoroOnnxRuntime().isEmpty())
        return no(QCoreApplication::translate("qb::ai", "The Kokoro engine is incomplete. Install it again from the settings page."));
    if (why)
        why->clear();
    return true;
}

KokoroEngine &KokoroEngine::instance()
{
    static KokoroEngine e;
    return e;
}

bool KokoroEngine::ensureLoaded(QString *error)
{
    QMutexLocker g(&m_mutex);
    if (m_api)
        return true;
    auto failed = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    QString why;
    if (!kokoroEngineUsable(&why))
        return failed(why);
    auto *lib = new QLibrary(kokoroLibrary());
    if (!lib->load()) {
        const QString e = lib->errorString();
        delete lib;
        return failed(QCoreApplication::translate("qb::ai", "The Kokoro engine could not be loaded: %1").arg(e));
    }
    auto get = reinterpret_cast<qbkokoro_get_api_fn>(lib->resolve("qbkokoro_get_api"));
    const qbkokoro_api *api = get ? get(1) : nullptr;
    if (!api || api->version < 1 || api->size < int(sizeof(qbkokoro_api))) {
        lib->unload();
        delete lib;
        return failed(QCoreApplication::translate("qb::ai", "The installed Kokoro engine is older than this version of Quillbinder "
                                                            "needs. Install the engine again from the settings page."));
    }
    m_lib = lib;
    m_api = api;
    return true;
}

QString KokoroEngine::version() const
{
    return m_api ? QString::fromUtf8(m_api->engine_version()) : QString();
}

void KokoroEngine::unloadForTests()
{
    QMutexLocker g(&m_mutex);
    if (m_lib) {
        m_lib->unload();
        delete m_lib;
    }
    m_lib = nullptr;
    m_api = nullptr;
}

bool kokoroPhonemize(const QString &language, const QString &text, QString *phonemes, QString *error)
{
    KokoroEngine &e = KokoroEngine::instance();
    QString why;
    if (!e.ensureLoaded(&why)) {
        if (error)
            *error = why;
        return false;
    }
    const QByteArray data = QFile::encodeName(kokoroEspeakData()), lang = language.toUtf8(), t = text.toUtf8();
    char *out = nullptr;
    const int rc = e.api()->phonemize(data.constData(), lang.constData(), t.constData(), &out);
    if (rc != QBKOKORO_OK) {
        if (error)
            *error = QString::fromUtf8(e.api()->last_error());
        return false;
    }
    if (phonemes)
        *phonemes = QString::fromUtf8(out);
    e.api()->free_text(out);
    return true;
}

} // namespace ai
} // namespace qb
